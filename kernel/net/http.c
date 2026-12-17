/*
 * zwOS - kernel/net/http.c
 * Klien HTTP/HTTPS di atas stack TCP/IP zwOS.
 * HTTPS menggunakan mbedTLS (diaktifkan melalui ZWOS_USE_MBEDTLS).
 */

#include "net.h"
#include "http.h"
#include "tls.h"
#include "../timer.h"
#include "kernel.h"

/* ---------- Helper: panjang string ---------- */
u32 http_strlen(const char *s) {
	u32 n = 0;
	while (s[n]) n++;
	return n;
}
static int http_strncmp(const char *a, const char *b, u32 n) {
	u32 i;
	for (i = 0; i < n; i++) {
		if (a[i] != b[i]) return (u8)a[i] - (u8)b[i];
		if (a[i] == 0) return 0;
	}
	return 0;
}

/* ---------- Parse URL ---------- */
void http_parse_url(const char *url, struct net_http_req *req) {
	kmemset(req, 0, sizeof(*req));
	http_strcpy(req->url, url);
	req->port = 80;
	req->use_ssl = 0;

	const char *p = url;
	if (http_strncmp(p, "https://", 8) == 0) {
		req->use_ssl = 1; req->port = 443; p += 8;
	} else if (http_strncmp(p, "http://", 7) == 0) {
		p += 7;
	}

	char host[128]; int i = 0;
	while (*p && *p != '/' && *p != ':' && i < 127) host[i++] = *p++;
	host[i] = 0;
	http_strcpy(req->host, host);

	if (*p == ':') {
		p++;
		int port = 0;
		while (*p >= '0' && *p <= '9') { port = port * 10 + (*p - '0'); p++; }
		req->port = (u16)port;
	}
	if (*p == '/') {
		http_strcpy(req->path, p);
	} else {
		http_strcpy(req->path, "/");
	}
}

void http_strcpy(char *dst, const char *src) {
	while ((*dst++ = *src++));
}

/* ---------- Parse host "a.b.c.d" ---------- */
static int http_parse_ip(const char *host, struct net_ipv4_addr *ip) {
	int vals[4]; int vi = 0; int cur = 0; int has = 0;
	const char *hp = host;
	while (*hp) {
		if (*hp >= '0' && *hp <= '9') { cur = cur * 10 + (*hp - '0'); has = 1; }
		else if (*hp == '.') {
			if (has && vi < 4) { vals[vi++] = cur; cur = 0; has = 0; }
			else return -1;
		} else break;
		hp++;
	}
	if (has && vi < 4) vals[vi++] = cur;
	if (vi == 4) {
		ip->a[0] = (u8)vals[0]; ip->a[1] = (u8)vals[1];
		ip->a[2] = (u8)vals[2]; ip->a[3] = (u8)vals[3];
		return 0;
	}
	return -1;
}

/* ---------- HTTP GET (plain) ---------- */
static int http_get_plain(struct net_http_req *req, u8 *out, u32 out_max, u32 *out_len) {
	if (out_len) *out_len = 0;
	if (!out || out_max == 0) return -1;

	struct net_ipv4_addr ip;
	if (http_parse_ip(req->host, &ip) < 0) {
		kputs("[zwOS] HTTP: DNS belum diimplementasi; gunakan IP numerik.\n");
		return -1;
	}

	struct net_tcp_conn c;
	kmemset(&c, 0, sizeof(c));
	if (net_tcp_connect(&c, ip, req->port) < 0) return -1;

	int waited = 0;
	while (!net_tcp_connected(&c) && waited < 300) {
		net_poll();
		timer_wait(2);
		waited++;
	}
	if (!net_tcp_connected(&c)) {
		kputs("[zwOS] HTTP: gagal terhubung ke server.\n");
		return -1;
	}

	/* Bangun permintaan HTTP GET. */
	char reqline[512];
	int n = 0;
	n += http_append(reqline + n, 512 - n, "GET ");
	n += http_append(reqline + n, 512 - n, req->path);
	n += http_append(reqline + n, 512 - n, " HTTP/1.1\r\nHost: ");
	n += http_append(reqline + n, 512 - n, req->host);
	n += http_append(reqline + n, 512 - n, "\r\nConnection: close\r\n\r\n");
	net_tcp_send(&c, reqline, (u16)n);

	u32 total = 0;
	int waited2 = 0;
	while (total < out_max - 1 && waited2 < 800) {
		net_poll();
		int r = net_tcp_recv(&c, out + total, (u16)(out_max - 1 - total));
		if (r > 0) { total += r; waited2 = 0; }
		else { waited2++; timer_wait(2); }
		if (c.done) break;
	}
	out[total] = 0;
	if (out_len) *out_len = total;
	return 0;
}

int http_append(char *dst, u32 max, const char *src) {
	u32 n = 0;
	while (*src && n < max - 1) { dst[n++] = *src++; }
	dst[n] = 0;
	return n;
}

/* ---------- HTTPS via mbedTLS ---------- */
static int http_get_tls(struct net_http_req *req, u8 *out, u32 out_max, u32 *out_len) {
	if (out_len) *out_len = 0;
	if (!out || out_max == 0) return -1;

#ifdef ZWOS_USE_MBEDTLS
	struct net_ipv4_addr ip;
	if (http_parse_ip(req->host, &ip) < 0) {
		kputs("[zwOS] HTTPS: DNS belum diimplementasi; gunakan IP numerik.\n");
		return -1;
	}

	/* Buka soket TCP melalui e1000. */
	int sockfd = tls_tcp_open(&ip, req->port);
	if (sockfd < 0) {
		kputs("[zwOS] HTTPS: gagal buka soket TCP.\n");
		return -1;
	}

	/* TLS handshake. */
	if (tls_handshake(sockfd, req->host) < 0) {
		kputs("[zwOS] HTTPS: TLS handshake gagal.\n");
		tls_close(sockfd);
		return -1;
	}

	/* Kirim permintaan HTTP GET melalui TLS. */
	char reqline[512];
	int n = 0;
	n += http_append(reqline + n, 512 - n, "GET ");
	n += http_append(reqline + n, 512 - n, req->path);
	n += http_append(reqline + n, 512 - n, " HTTP/1.1\r\nHost: ");
	n += http_append(reqline + n, 512 - n, req->host);
	n += http_append(reqline + n, 512 - n, "\r\nConnection: close\r\n\r\n");
	tls_send(sockfd, (const u8 *)reqline, (u32)n);

	/* Baca respons. */
	u32 total = 0;
	int waited2 = 0;
	while (total < out_max - 1 && waited2 < 800) {
		net_poll();
		int r = tls_recv(sockfd, out + total, out_max - 1 - total);
		if (r > 0) { total += r; waited2 = 0; }
		else { waited2++; timer_wait(2); }
	}
	out[total] = 0;
	if (out_len) *out_len = total;

	tls_close(sockfd);
	return 0;
#else
	(void)req; (void)out; (void)out_max; (void)out_len;
	kputs("[zwOS] HTTPS: mbedTLS tidak diaktifkan (ZWOS_USE_MBEDTLS).\n");
	return -1;
#endif
}

/* ---------- API publik ---------- */
int net_http_get(struct net_http_req *req, u8 *out, u32 out_max, u32 *out_len) {
	if (req->use_ssl)
		return http_get_tls(req, out, out_max, out_len);
	return http_get_plain(req, out, out_max, out_len);
}
