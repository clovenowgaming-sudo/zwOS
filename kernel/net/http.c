/*
 * zwOS - kernel/net/http.c
 * Klien HTTP sederhana (GET) di atas stack TCP/IP zwOS.
 * Mendukung HTTP/1.1. HTTPS (TLS) ditandai dan siap untuk dihubungkan
 * dengan mbedTLS (lihat README.md).
 */

#include "net.h"
#include "../timer.h"
#include "kernel.h"

/* Pisahkan URL menjadi host + path + port. Contoh:
 * "http://example.com/index.html" -> host=example.com, path=/index.html, port=80
 */
void http_parse_url(const char *url, struct net_http_req *req) {
	kmemset(req, 0, sizeof(*req));
	kstrcpy(req->url, url);
	req->port = 80;
	req->use_ssl = 0;

	const char *p = url;
	if (kstrncmp(p, "https://", 8) == 0) { req->use_ssl = 1; req->port = 443; p += 8; }
	else if (kstrncmp(p, "http://", 7) == 0) { p += 7; }

	/* Ambil host hingga '/' atau akhir. */
	char host[128]; int i = 0;
	while (*p && *p != '/' && *p != ':' && i < 127) host[i++] = *p++;
	host[i] = 0;
	kstrcpy(req->host, host);

	if (*p == ':') {
		p++;
		int port = 0;
		while (*p >= '0' && *p <= '9') { port = port * 10 + (*p - '0'); p++; }
		req->port = (u16)port;
	}
	/* Path. */
	if (*p == '/') {
		kstrcpy(req->path, p);
	} else {
		kstrcpy(req->path, "/");
	}
}

int net_http_get(struct net_http_req *req, u8 *out, u32 out_max, u32 *out_len) {
	if (out_len) *out_len = 0;
	if (!out || out_max == 0) return -1;

	if (req->use_ssl) {
		kputs("[zwOS] HTTPS: mbedTLS belum diintegrasi (lihat README).\n");
		return -1;
	}

	struct net_ipv4_addr ip;
	/* Catatan: DNS belum diimplementasi; gunakan IP langsung dalam host jika berupa angka. */
	/* Untuk demo, coba interpretasi host sebagai IP "a.b.c.d". */
	int ok = 0;
	/* Parse host "a.b.c.d" secara manual. */
	const char *hp = req->host;
	if (hp) {
		int vals[4]; int vi=0; int cur=0; int has=0;
		while (*hp) {
			if (*hp >= '0' && *hp <= '9') { cur = cur*10 + (*hp-'0'); has=1; }
			else if (*hp == '.') {
				if (has && vi<4) { vals[vi++]=cur; cur=0; has=0; }
				else { return -1; }
			} else break;
			hp++;
		}
		if (has && vi<4) vals[vi++]=cur;
		if (vi==4) {
			ip.a[0]=(u8)vals[0]; ip.a[1]=(u8)vals[1];
			ip.a[2]=(u8)vals[2]; ip.a[3]=(u8)vals[3];
			ok = 1;
		}
	}
	if (!ok) {
		kputs("[zwOS] DNS belum diimplementasi; gunakan IP numerik.\n");
		return -1;
	}

	struct net_tcp_conn c;
	kmemset(&c, 0, sizeof(c));
	if (net_tcp_connect(&c, ip, req->port) < 0) return -1;

	/* Tunggu handshake sederhana (poll beberapa kali). */
	int waited = 0;
	while (!net_tcp_connected(&c) && waited < 200) {
		net_poll();
		timer_wait(2);
		waited++;
	}
	if (!net_tcp_connected(&c)) {
		kputs("[zwOS] Gagal terhubung ke server.\n");
		return -1;
	}

	/* Kirim permintaan HTTP GET. */
	char reqline[256];
	int n = 0;
#define APPEND(s) do { \
		int _l = kstrnlen(s, 256 - n); \
		kstrncpy(reqline + n, s, 256 - n); \
		n += _l; \
	} while (0)
	APPEND("GET ");
	APPEND(req->path);
	APPEND(" HTTP/1.1\r\nHost: ");
	APPEND(req->host);
	APPEND("\r\nConnection: close\r\n\r\n");
#undef APPEND
	net_tcp_send(&c, reqline, (u16)n);

	/* Baca respons. */
	u32 total = 0;
	int waited2 = 0;
	while (total < out_max - 1 && waited2 < 500) {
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
