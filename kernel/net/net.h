/*
 * zwOS - kernel/net/net.h
 * Stack TCP/IP minimal + klien HTTP untuk zwBrowser.
 * Layer: Ethernet -> ARP -> IPv4 -> TCP -> HTTP.
 */

#ifndef ZWOS_NET_H
#define ZWOS_NET_H

#include "kernel.h"

#define NET_MAX_PACKET 2048
#define NET_TCP_MAX_CONN 4
#define NET_HTTP_MAX_URL 256

/* ---------- Alamat ---------- */
struct net_eth_addr { u8 a[6]; };
struct net_ipv4_addr { u8 a[4]; };

/* ---------- Status koneksi TCP ---------- */
enum net_tcp_state {
	NET_TCP_CLOSED,
	NET_TCP_SYN_SENT,
	NET_TCP_ESTABLISHED,
	NET_TCP_CLOSE_WAIT,
};

struct net_tcp_conn {
	enum net_tcp_state state;
	struct net_ipv4_addr rip;  /* IP remote */
	u16 rport;
	u16 lport;
	u32 seq, ack;
	int connected;
	u8 rx_buf[NET_MAX_PACKET];
	int rx_len;
	int rx_offset;
	int done;
};

/* ---------- API inisialisasi / poll ---------- */
void net_init(void);
void net_poll(void);   /* dipanggil setiap iterasi loop utama */

/* ---------- Koneksi TCP ---------- */
int net_tcp_connect(struct net_tcp_conn *c, struct net_ipv4_addr rip, u16 port);
int net_tcp_send(struct net_tcp_conn *c, const void *data, u16 len);
int net_tcp_recv(struct net_tcp_conn *c, void *buf, u16 maxlen);
int net_tcp_connected(struct net_tcp_conn *c);

/* ---------- Klien HTTP sederhana ---------- */
struct net_http_req {
	char url[NET_HTTP_MAX_URL];
	char host[128];
	char path[128];
	u16 port;
	int use_ssl;
};

/* uraikan URL ke dalam req (host/path/port/ssl). */
void http_parse_url(const char *url, struct net_http_req *req);

/* Mengambil halaman HTTP. Mengembalikan 0 jika sukses, isi respons di out (maks out_max). */
int net_http_get(struct net_http_req *req, u8 *out, u32 out_max, u32 *out_len);

#endif /* ZWOS_NET_H */
