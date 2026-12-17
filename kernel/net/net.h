/*
 * zwOS - kernel/net/net.h
 * Stack TCP/IP lengkap + klien HTTP/HTTPS (mbedTLS).
 * Layer: Ethernet -> ARP -> IPv4 -> ICMP/UDP/TCP -> HTTP/TLS.
 */

#ifndef ZWOS_NET_H
#define ZWOS_NET_H

#include "kernel.h"

#define NET_MAX_PACKET 2048
#define NET_TCP_MAX_CONN 8
#define NET_HTTP_MAX_URL 512
#define NET_DHCP_TIMEOUT 200

/* ---------- Alamat ---------- */
struct net_eth_addr { u8 a[6]; };
struct net_ipv4_addr { u8 a[4]; };

/* ---------- Status koneksi TCP ---------- */
enum net_tcp_state {
	NET_TCP_CLOSED,
	NET_TCP_SYN_SENT,
	NET_TCP_SYN_RECEIVED,
	NET_TCP_ESTABLISHED,
	NET_TCP_CLOSE_WAIT,
	NET_TCP_LAST_ACK,
};

struct net_tcp_conn {
	enum net_tcp_state state;
	struct net_ipv4_addr rip;
	u16 rport;
	u16 lport;
	u32 seq, ack;
	int connected;
	u8 rx_buf[NET_MAX_PACKET];
	int rx_len;
	int rx_offset;
	int done;
	int fin_sent;
};

/* ---------- API inisialisasi / poll ---------- */
void net_init(void);
void net_poll(void);

/* ---------- DHCP ---------- */
int net_dhcp_start(void);
struct net_ipv4_addr net_get_ip(void);

/* ---------- Koneksi TCP ---------- */
int net_tcp_connect(struct net_tcp_conn *c, struct net_ipv4_addr rip, u16 port);
int net_tcp_send(struct net_tcp_conn *c, const void *data, u16 len);
int net_tcp_recv(struct net_tcp_conn *c, void *buf, u16 maxlen);
int net_tcp_connected(struct net_tcp_conn *c);

/* Ambil koneksi TCP yang sudah terhubung (digunakan oleh lapisan TLS). */
struct net_tcp_conn *net_tcp_get_established(void);

/* ---------- Klien HTTP/HTTPS ---------- */
struct net_http_req {
	char url[NET_HTTP_MAX_URL];
	char host[128];
	char path[128];
	u16 port;
	int use_ssl;
};

/* Mengambil halaman HTTP/HTTPS. Mengembalikan 0 jika sukses. */
int net_http_get(struct net_http_req *req, u8 *out, u32 out_max, u32 *out_len);

/* ---------- mbedTLS wrapper (opsional) ---------- */
#ifdef ZWOS_USE_MBEDTLS
int net_tls_connect(int sockfd, const char *host);
int net_tls_send(int sockfd, const u8 *buf, u32 len);
int net_tls_recv(int sockfd, u8 *buf, u32 len);
void net_tls_close(int sockfd);
#endif

#endif /* ZWOS_NET_H */
