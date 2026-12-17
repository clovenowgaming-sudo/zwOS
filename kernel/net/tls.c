/*
 * zwOS - kernel/net/tls.c
 * Wrapper mbedTLS untuk soket TLS (HTTPS).
 *
 * Arsitektur:
 *   - Transport: TCP melalui stack net.c (net_tcp_connect/send/recv)
 *   - TLS layer: mbedTLS ssl_context dengan fungsi io_callback custom
 *   - Entropy: mbedtls_entropy + ctr_drbg
 *
 * Diaktifkan hanya ketika ZWOS_USE_MBEDTLS didefinisikan.
 */

#ifdef ZWOS_USE_MBEDTLS

#include "tls.h"
#include "net.h"
#include "http.h"
#include "kernel.h"
#include "../timer.h"

#include <mbedtls/net_sockets.h>
#include <mbedtls/ssl.h>
#include <mbedtls/entropy.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/error.h>
#include <mbedtls/debug.h>

#define TLS_MAX_SESSIONS 4

struct tls_session {
	int sockfd;
	mbedtls_net_context net_ctx;
	mbedtls_ssl_context ssl;
	mbedtls_ssl_config conf;
	mbedtls_entropy_context entropy;
	mbedtls_ctr_drbg_context ctr_drbg;
	int initialized;
	int connected;
};

static struct tls_session tls_sessions[TLS_MAX_SESSIONS];

static int tls_alloc(void) {
	for (int i = 0; i < TLS_MAX_SESSIONS; i++) {
		if (!tls_sessions[i].initialized) {
			kmemset(&tls_sessions[i], 0, sizeof(tls_sessions[i]));
			tls_sessions[i].initialized = 1;
			tls_sessions[i].sockfd = i;
			return i;
		}
	}
	return -1;
}

static void tls_free(int sockfd) {
	if (sockfd < 0 || sockfd >= TLS_MAX_SESSIONS) return;
	struct tls_session *s = &tls_sessions[sockfd];
	if (!s->initialized) return;
	mbedtls_ssl_free(&s->ssl);
	mbedtls_ssl_config_free(&s->conf);
	mbedtls_ctr_drbg_free(&s->ctr_drbg);
	mbedtls_entropy_free(&s->entropy);
	kmemset(s, 0, sizeof(*s));
}

static int tls_my_send(void *ctx, const unsigned char *buf, size_t len) {
	int sockfd = (int)(intptr_t)ctx;
	struct tls_session *s = &tls_sessions[sockfd];
	if (!s->initialized) return -1;
	struct net_tcp_conn *c = net_tcp_get_established();
	if (!c) return -1;
	int r = net_tcp_send(c, buf, (u16)len);
	return r < 0 ? -1 : (int)r;
}

static int tls_my_recv(void *ctx, unsigned char *buf, size_t len) {
	int sockfd = (int)(intptr_t)ctx;
	struct tls_session *s = &tls_sessions[sockfd];
	if (!s->initialized) return -1;
	struct net_tcp_conn *c = net_tcp_get_established();
	if (!c) return -1;
	int r = net_tcp_recv(c, buf, (u16)len);
	if (r <= 0) return 0;
	return r;
}

int tls_tcp_open(struct net_ipv4_addr *ip, u16 port) {
	int sockfd = tls_alloc();
	if (sockfd < 0) return -1;
	struct net_tcp_conn c;
	kmemset(&c, 0, sizeof(c));
	if (net_tcp_connect(&c, *ip, port) < 0) {
		tls_free(sockfd);
		return -1;
	}
	/* Tunggu handshake TCP. */
	int waited = 0;
	while (!net_tcp_connected(&c) && waited < 300) {
		net_poll();
		timer_wait(2);
		waited++;
	}
	if (!net_tcp_connected(&c)) {
		tls_free(sockfd);
		return -1;
	}
	return sockfd;
}

int tls_handshake(int sockfd, const char *host) {
	if (sockfd < 0 || sockfd >= TLS_MAX_SESSIONS) return -1;
	struct tls_session *s = &tls_sessions[sockfd];

	mbedtls_net_init(&s->net_ctx);
	mbedtls_ssl_init(&s->ssl);
	mbedtls_ssl_config_init(&s->conf);
	mbedtls_entropy_init(&s->entropy);
	mbedtls_ctr_drbg_init(&s->ctr_drbg);

	int ret;
	const char *pers = "zwos_tls";
	ret = mbedtls_ctr_drbg_seed(&s->ctr_drbg, mbedtls_entropy_func, &s->entropy,
	                            (const unsigned char *)pers, http_strlen(pers));
	if (ret != 0) return -1;

	ret = mbedtls_ssl_config_defaults(&s->conf,
		MBEDTLS_SSL_IS_CLIENT,
		MBEDTLS_SSL_TRANSPORT_STREAM,
		MBEDTLS_SSL_PRESET_DEFAULT);
	if (ret != 0) return -1;

	mbedtls_ssl_conf_rng(&s->conf, mbedtls_ctr_drbg_random, &s->ctr_drbg);
	/* Tidak verifikasi sertifikat untuk pengembangan (TODO: tambahkan CA). */
	mbedtls_ssl_conf_authmode(&s->conf, MBEDTLS_SSL_VERIFY_NONE);
	mbedtls_ssl_conf_dbg(&s->conf, 0, 0);

	ret = mbedtls_ssl_setup(&s->ssl, &s->conf);
	if (ret != 0) return -1;

	ret = mbedtls_ssl_set_hostname(&s->ssl, host);
	if (ret != 0) return -1;

	mbedtls_ssl_set_bio(&s->ssl, (void *)(intptr_t)sockfd, tls_my_send, tls_my_recv, 0);

	/* Handshake loop. */
	while ((ret = mbedtls_ssl_handshake(&s->ssl)) != 0) {
		if (ret != MBEDTLS_ERR_SSL_WANT_READ && ret != MBEDTLS_ERR_SSL_WANT_WRITE) {
			kprintf("[zwOS] TLS: handshake error -%04X\n", -ret);
			return -1;
		}
		net_poll();
		timer_wait(2);
	}

	s->connected = 1;
	return 0;
}

int tls_send(int sockfd, const u8 *buf, u32 len) {
	if (sockfd < 0 || sockfd >= TLS_MAX_SESSIONS) return -1;
	struct tls_session *s = &tls_sessions[sockfd];
	if (!s->initialized || !s->connected) return -1;
	int ret = mbedtls_ssl_write(&s->ssl, buf, len);
	if (ret < 0) return -1;
	return ret;
}

int tls_recv(int sockfd, u8 *buf, u32 len) {
	if (sockfd < 0 || sockfd >= TLS_MAX_SESSIONS) return -1;
	struct tls_session *s = &tls_sessions[sockfd];
	if (!s->initialized || !s->connected) return -1;
	int ret = mbedtls_ssl_read(&s->ssl, buf, len);
	if (ret < 0) return 0;
	return ret;
}

void tls_close(int sockfd) {
	tls_free(sockfd);
}

#endif /* ZWOS_USE_MBEDTLS */
