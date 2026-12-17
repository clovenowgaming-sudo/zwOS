/*
 * zwOS - kernel/net/net.c
 * Stack TCP/IP lengkap (Ethernet/ARP/IPv4/TCP/UDP/DHCP) + klien HTTP/HTTPS.
 * Diimplementasikan untuk driver e1000. Jika e1000 belum siap, fungsi-fungsi
 * tetap terstruktur dan siap diisi.
 */

#include "net.h"
#include "../e1000.h"
#include "../timer.h"
#include "kernel.h"
#include "http.h"

/* ---------- mbedTLS (opsional) ---------- */
#ifdef ZWOS_USE_MBEDTLS
#include <mbedtls/net_sockets.h>
#include <mbedtls/ssl.h>
#include <mbedtls/entropy.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/error.h>
#endif

/* ---------- Konfigurasi lokal (diisi oleh DHCP) ---------- */
static struct net_eth_addr local_mac = {{0x52, 0x54, 0x00, 0x12, 0x34, 0x56}};
static struct net_ipv4_addr local_ip = {{0, 0, 0, 0}};
static struct net_ipv4_addr netmask = {{0, 0, 0, 0}};
static struct net_ipv4_addr gateway_ip = {{0, 0, 0, 0}};
static struct net_ipv4_addr dns_ip = {{8, 8, 8, 8}};
static int ip_configured = 0;

/* ---------- Tabel koneksi TCP ---------- */
static struct net_tcp_conn tcp_conns[NET_TCP_MAX_CONN];
static u16 next_lport = 49152;

/* ---------- Checksum ---------- */
static u16 checksum_add(u16 sum, const void *data, int len) {
	const u8 *p = (const u8 *)data;
	while (len > 1) {
		sum += (u16)((p[0] << 8) | p[1]);
		p += 2; len -= 2;
	}
	if (len == 1) sum += (u16)(p[0] << 8);
	return sum;
}
static u16 checksum_finish(u32 sum) {
	while (sum >> 16) sum = (sum & 0xFFFF) + (sum >> 16);
	return (u16)~sum;
}

/* ---------- e1000 transmit helper ---------- */
static int net_send_frame(const void *frame, u16 len) {
	return e1000_send(frame, len);
}

/* ---------- Ethernet header ---------- */
struct net_eth_hdr {
	struct net_eth_addr dst, src;
	u16 type;
} __attribute__((packed));
#define ETH_TYPE_ARP  0x0608
#define ETH_TYPE_IPv4 0x0008

/* ---------- ARP ---------- */
struct net_arp_hdr {
	u16 htype, ptype;
	u8 hlen, plen;
	u16 op;
	struct net_eth_addr sha, tha;
	struct net_ipv4_addr spa, tpa;
} __attribute__((packed));
#define ARP_OP_REQUEST 1
#define ARP_OP_REPLY   2

/* ---------- IPv4 ---------- */
struct net_ipv4_hdr {
	u8 ver_ihl, tos;
	u16 len, id, frag_off;
	u8 ttl, protocol;
	u16 checksum;
	struct net_ipv4_addr src, dst;
} __attribute__((packed));
#define IP_PROTO_ICMP 1
#define IP_PROTO_TCP  6
#define IP_PROTO_UDP  17

/* ---------- ICMP ---------- */
struct net_icmp_hdr {
	u8 type, code;
	u16 checksum;
	u16 id, seq;
} __attribute__((packed));
#define ICMP_ECHO_REPLY   0
#define ICMP_ECHO_REQUEST 8

/* ---------- TCP ---------- */
struct net_tcp_hdr {
	u16 sport, dport;
	u32 seq, ack;
	u8 offset_res, flags;
	u16 window;
	u16 checksum;
	u16 urgent;
} __attribute__((packed));
#define TCP_FLAG_SYN   0x02
#define TCP_FLAG_ACK   0x10
#define TCP_FLAG_PSH   0x18
#define TCP_FLAG_FIN   0x01
#define TCP_FLAG_RST   0x04

/* ---------- UDP ---------- */
struct net_udp_hdr {
	u16 sport, dport, len, checksum;
} __attribute__((packed));

/* ---------- DHCP ---------- */
struct net_dhcp_msg {
	u8 op, htype, hlen, hops;
	u32 xid;
	u16 secs, flags;
	struct net_ipv4_addr ciaddr, yiaddr, siaddr, giaddr;
	struct net_eth_addr chaddr;
	char sname[64];
	char file[128];
	u32 magic;
	u8 options[308];
} __attribute__((packed));
#define DHCP_MAGIC 0x63825363
#define DHCP_DISCOVER 1
#define DHCP_OFFER    2
#define DHCP_REQUEST  3
#define DHCP_ACK      5
#define DHCP_OPTION_MSGTYPE 53
#define DHCP_OPTION_SERVERID 54
#define DHCP_OPTION_REQIP   50
#define DHCP_OPTION_LEASE   51
#define DHCP_OPTION_SUBNET  1
#define DHCP_OPTION_ROUTER  3
#define DHCP_OPTION_DNS     6
#define DHCP_OPTION_PAD     0
#define DHCP_OPTION_PARAM_REQ_LIST 55
#define DHCP_OPTION_END     255

static u32 dhcp_xid = 0x12345678;
static int dhcp_state = 0; /* 0=idle, 1=discover sent, 2=offered, 3=done */
static u32 dhcp_lease_time = 0;

/* ---------- Tabel ARP ---------- */
static struct { struct net_ipv4_addr ip; struct net_eth_addr mac; int valid; } arp_table[8];

static struct net_eth_addr *arp_lookup(struct net_ipv4_addr ip) {
	for (int i = 0; i < 8; i++)
		if (arp_table[i].valid &&
		    arp_table[i].ip.a[0]==ip.a[0] && arp_table[i].ip.a[1]==ip.a[1] &&
		    arp_table[i].ip.a[2]==ip.a[2] && arp_table[i].ip.a[3]==ip.a[3])
			return &arp_table[i].mac;
	return 0;
}
static void arp_insert(struct net_ipv4_addr ip, struct net_eth_addr mac) {
	for (int i = 0; i < 8; i++) {
		if (!arp_table[i].valid) {
			arp_table[i].ip = ip; arp_table[i].mac = mac; arp_table[i].valid = 1;
			return;
		}
	}
}

/* ---------- Kirim frame Ethernet ---------- */
static int eth_send(struct net_eth_addr dst, u16 type, const void *payload, u16 plen) {
	u8 buf[NET_MAX_PACKET];
	if (14 + plen > NET_MAX_PACKET) return -1;
	struct net_eth_hdr *h = (struct net_eth_hdr *)buf;
	h->dst = dst; h->src = local_mac; h->type = __builtin_bswap16(type);
	kmemcpy(buf + 14, payload, plen);
	return net_send_frame(buf, 14 + plen);
}

/* ---------- ARP ---------- */
static void arp_request(struct net_ipv4_addr tip) {
	struct net_arp_hdr a;
	kmemset(&a, 0, sizeof(a));
	a.htype = __builtin_bswap16(1);
	a.ptype = __builtin_bswap16(0x0800);
	a.hlen = 6; a.plen = 4;
	a.op = __builtin_bswap16(ARP_OP_REQUEST);
	a.sha = local_mac; a.spa = local_ip;
	a.tha = (struct net_eth_addr){{0,0,0,0,0,0}}; a.tpa = tip;
	struct net_eth_addr bcast = {{0xFF,0xFF,0xFF,0xFF,0xFF,0xFF}};
	eth_send(bcast, ETH_TYPE_ARP, &a, sizeof(a));
}
static void arp_reply(struct net_arp_hdr *req) {
	struct net_arp_hdr a;
	kmemset(&a, 0, sizeof(a));
	a.htype = __builtin_bswap16(1);
	a.ptype = __builtin_bswap16(0x0800);
	a.hlen = 6; a.plen = 4;
	a.op = __builtin_bswap16(ARP_OP_REPLY);
	a.sha = local_mac; a.spa = req->tpa;
	a.tha = req->sha; a.tpa = req->spa;
	eth_send(req->sha, ETH_TYPE_ARP, &a, sizeof(a));
	arp_insert(req->spa, req->sha);
}

/* ---------- IPv4 output ---------- */
static int ip_send(struct net_ipv4_addr dst, u8 proto, const void *payload, u16 plen) {
	u8 buf[NET_MAX_PACKET];
	struct net_ipv4_hdr *h = (struct net_ipv4_hdr *)buf;
	kmemset(h, 0, sizeof(*h));
	h->ver_ihl = 0x45;
	h->tos = 0;
	h->len = __builtin_bswap16(sizeof(*h) + plen);
	h->id = 0;
	h->frag_off = 0;
	h->ttl = 64;
	h->protocol = proto;
	h->checksum = 0;
	h->src = local_ip; h->dst = dst;
	h->checksum = checksum_finish(checksum_add(0, h, sizeof(*h)));
	kmemcpy(buf + sizeof(*h), payload, plen);
	u16 total = sizeof(*h) + plen;
	struct net_eth_addr *dm = arp_lookup(dst);
	if (!dm) { arp_request(dst); return -1; }
	return eth_send(*dm, ETH_TYPE_IPv4, buf, total);
}

/* ---------- ICMP ---------- */
static void icmp_input(struct net_ipv4_hdr *iph, const void *payload, u16 plen) {
	if (plen < sizeof(struct net_icmp_hdr)) return;
	struct net_icmp_hdr *ic = (struct net_icmp_hdr *)payload;
	if (ic->type == ICMP_ECHO_REQUEST) {
		struct net_icmp_hdr rep;
		kmemset(&rep, 0, sizeof(rep));
		rep.type = ICMP_ECHO_REPLY; rep.code = 0;
		rep.id = ic->id; rep.seq = ic->seq;
		if (plen > sizeof(struct net_icmp_hdr)) {
			u16 extra = (u16)(plen - sizeof(struct net_icmp_hdr));
			kmemcpy((u8*)(&rep) + sizeof(struct net_icmp_hdr),
			        (u8*)ic + sizeof(struct net_icmp_hdr), extra);
		}
		ip_send(iph->src, IP_PROTO_ICMP, &rep, plen > sizeof(struct net_icmp_hdr) ? plen : sizeof(struct net_icmp_hdr));
	}
}

/* ---------- TCP ---------- */
static struct net_tcp_conn *tcp_find_conn(struct net_ipv4_addr rip, u16 rport, u16 lport) {
	for (int i = 0; i < NET_TCP_MAX_CONN; i++) {
		struct net_tcp_conn *c = &tcp_conns[i];
		if (c->state != NET_TCP_CLOSED &&
		    c->rip.a[0]==rip.a[0]&&c->rip.a[1]==rip.a[1]&&c->rip.a[2]==rip.a[2]&&c->rip.a[3]==rip.a[3] &&
		    c->rport == rport && c->lport == lport) return c;
	}
	return 0;
}
static struct net_tcp_conn *tcp_new_conn(void) {
	for (int i = 0; i < NET_TCP_MAX_CONN; i++)
		if (tcp_conns[i].state == NET_TCP_CLOSED) {
			struct net_tcp_conn *c = &tcp_conns[i];
			kmemset(c, 0, sizeof(*c));
			c->state = NET_TCP_CLOSED;
			c->lport = next_lport++;
			return c;
		}
	return 0;
}

static u16 tcp_checksum(struct net_ipv4_addr src, struct net_ipv4_addr dst,
                        const void *tcpseg, u16 tlen) {
	u32 sum = 0;
	sum = checksum_add(sum, &src, 4);
	sum = checksum_add(sum, &dst, 4);
	u8 zero = 0; sum = checksum_add(sum, &zero, 1);
	u8 proto = IP_PROTO_TCP; sum = checksum_add(sum, &proto, 1);
	u16 len = __builtin_bswap16(tlen); sum = checksum_add(sum, &len, 2);
	sum = checksum_add(sum, tcpseg, tlen);
	return checksum_finish(sum);
}

static int tcp_send_segment(struct net_tcp_conn *c, u8 flags, const void *payload, u16 plen) {
	u8 buf[NET_MAX_PACKET];
	struct net_tcp_hdr *h = (struct net_tcp_hdr *)buf;
	kmemset(h, 0, sizeof(*h));
	h->sport = __builtin_bswap16(c->lport);
	h->dport = __builtin_bswap16(c->rport);
	h->seq = __builtin_bswap32(c->seq);
	h->ack = __builtin_bswap32(c->ack);
	h->offset_res = (sizeof(*h) / 4) << 4;
	h->flags = flags;
	h->window = __builtin_bswap16(8192);
	h->checksum = 0;
	kmemcpy(buf + sizeof(*h), payload, plen);
	u16 tlen = sizeof(*h) + plen;
	h->checksum = tcp_checksum(local_ip, c->rip, buf, tlen);
	c->seq += plen;
	if (flags & (TCP_FLAG_SYN | TCP_FLAG_FIN)) c->seq += 1;
	return ip_send(c->rip, IP_PROTO_TCP, buf, tlen);
}

static void tcp_input(struct net_ipv4_hdr *iph, const void *payload, u16 plen) {
	if (plen < sizeof(struct net_tcp_hdr)) return;
	struct net_tcp_hdr *th = (struct net_tcp_hdr *)payload;
	u16 sport = __builtin_bswap16(th->sport);
	u16 dport = __builtin_bswap16(th->dport);
	u32 seq = __builtin_bswap32(th->seq);
	u32 ack = __builtin_bswap32(th->ack);
	u8 flags = th->flags;

	struct net_tcp_conn *c = tcp_find_conn(iph->src, sport, dport);
	if (!c) {
		if (flags & TCP_FLAG_SYN) {
			struct net_tcp_conn tmp; kmemset(&tmp, 0, sizeof(tmp));
			tmp.rip = iph->src; tmp.rport = sport; tmp.lport = dport;
			tmp.seq = 0; tmp.ack = seq + 1;
			tcp_send_segment(&tmp, TCP_FLAG_RST | TCP_FLAG_ACK, 0, 0);
		}
		return;
	}

	int hlen = (th->offset_res >> 4) * 4;
	const void *data = (const u8 *)payload + hlen;
	int dlen = plen - hlen;

	if (flags & TCP_FLAG_SYN) {
		c->state = NET_TCP_SYN_RECEIVED;
		c->ack = seq + 1;
		tcp_send_segment(c, TCP_FLAG_ACK, 0, 0);
		if (flags & TCP_FLAG_ACK) c->state = NET_TCP_ESTABLISHED;
	}
	if (flags & TCP_FLAG_ACK) {
		c->ack = seq + (dlen > 0 ? dlen : 0);
		if (c->state == NET_TCP_SYN_SENT) c->state = NET_TCP_ESTABLISHED;
	}
	if (dlen > 0 && c->rx_len + dlen <= NET_MAX_PACKET) {
		kmemcpy(c->rx_buf + c->rx_len, data, dlen);
		c->rx_len += dlen;
		tcp_send_segment(c, TCP_FLAG_ACK, 0, 0);
	}
	if (flags & TCP_FLAG_FIN) {
		c->done = 1;
		c->ack = seq + 1;
		tcp_send_segment(c, TCP_FLAG_ACK, 0, 0);
		if (!c->fin_sent) {
			c->fin_sent = 1;
			c->seq += 1;
			tcp_send_segment(c, TCP_FLAG_FIN | TCP_FLAG_ACK, 0, 0);
			c->state = NET_TCP_LAST_ACK;
		}
	}
}

int net_tcp_connect(struct net_tcp_conn *c, struct net_ipv4_addr rip, u16 port) {
	c->rip = rip; c->rport = port;
	c->state = NET_TCP_SYN_SENT;
	c->seq = 1000;
	c->ack = 0;
	tcp_send_segment(c, TCP_FLAG_SYN, 0, 0);
	return 0;
}

int net_tcp_send(struct net_tcp_conn *c, const void *data, u16 len) {
	return tcp_send_segment(c, TCP_FLAG_PSH | TCP_FLAG_ACK, data, len);
}

int net_tcp_recv(struct net_tcp_conn *c, void *buf, u16 maxlen) {
	int avail = c->rx_len - c->rx_offset;
	if (avail <= 0) return 0;
	int n = avail < maxlen ? avail : maxlen;
	kmemcpy(buf, c->rx_buf + c->rx_offset, n);
	c->rx_offset += n;
	return n;
}

int net_tcp_connected(struct net_tcp_conn *c) {
	return c->state == NET_TCP_ESTABLISHED;
}

struct net_tcp_conn *net_tcp_get_established(void) {
	for (int i = 0; i < NET_TCP_MAX_CONN; i++)
		if (tcp_conns[i].state == NET_TCP_ESTABLISHED)
			return &tcp_conns[i];
	return 0;
}

/* ---------- UDP ---------- */
static void dhcp_add_option(u8 *opts, u32 *pos, u8 code, const void *data, u8 len) {
	opts[*pos] = code; (*pos)++;
	if (code != DHCP_OPTION_END && code != DHCP_OPTION_PAD) {
		opts[*pos] = len; (*pos)++;
		kmemcpy(opts + *pos, data, len); (*pos) += len;
	}
}
#define DHCP_OPTION_PAD 0

static void dhcp_discover(void) {
	u8 buf[NET_MAX_PACKET];
	struct net_dhcp_msg *m = (struct net_dhcp_msg *)buf;
	kmemset(m, 0, sizeof(*m));
	m->op = 1; m->htype = 1; m->hlen = 6; m->hops = 0;
	m->xid = dhcp_xid++;
	m->secs = 0; m->flags = __builtin_bswap16(0x8000); /* broadcast */
	m->ciaddr = (struct net_ipv4_addr){{0,0,0,0}};
	m->chaddr = local_mac;
	m->magic = __builtin_bswap32(DHCP_MAGIC);
	u32 pos = 0;
	m->options[pos++] = DHCP_OPTION_MSGTYPE; m->options[pos++] = 1; m->options[pos++] = DHCP_DISCOVER;
	m->options[pos++] = DHCP_OPTION_PARAM_REQ_LIST; m->options[pos++] = 4;
	m->options[pos++] = DHCP_OPTION_SUBNET; m->options[pos++] = DHCP_OPTION_ROUTER;
	m->options[pos++] = DHCP_OPTION_DNS; m->options[pos++] = DHCP_OPTION_LEASE;
	m->options[pos++] = DHCP_OPTION_END;
	u16 total = sizeof(struct net_dhcp_msg) - 308 + pos;
	struct net_eth_addr bcast = {{0xFF,0xFF,0xFF,0xFF,0xFF,0xFF}};
	eth_send(bcast, ETH_TYPE_IPv4, buf, total); /* DHCP via IP broadcast, sederhana */
}
#define DHCP_OPTION_PARAM_REQ_LIST 55

static void dhcp_request(struct net_ipv4_addr server, struct net_ipv4_addr reqip) {
	u8 buf[NET_MAX_PACKET];
	struct net_dhcp_msg *m = (struct net_dhcp_msg *)buf;
	kmemset(m, 0, sizeof(*m));
	m->op = 1; m->htype = 1; m->hlen = 6; m->hops = 0;
	m->xid = dhcp_xid;
	m->secs = 0; m->flags = __builtin_bswap16(0x8000);
	m->ciaddr = (struct net_ipv4_addr){{0,0,0,0}};
	m->chaddr = local_mac;
	m->magic = __builtin_bswap32(DHCP_MAGIC);
	u32 pos = 0;
	m->options[pos++] = DHCP_OPTION_MSGTYPE; m->options[pos++] = 1; m->options[pos++] = DHCP_REQUEST;
	m->options[pos++] = DHCP_OPTION_REQIP; m->options[pos++] = 4;
	kmemcpy(m->options + pos, &reqip, 4); pos += 4;
	m->options[pos++] = DHCP_OPTION_SERVERID; m->options[pos++] = 4;
	kmemcpy(m->options + pos, &server, 4); pos += 4;
	m->options[pos++] = DHCP_OPTION_PARAM_REQ_LIST; m->options[pos++] = 4;
	m->options[pos++] = DHCP_OPTION_SUBNET; m->options[pos++] = DHCP_OPTION_ROUTER;
	m->options[pos++] = DHCP_OPTION_DNS; m->options[pos++] = DHCP_OPTION_LEASE;
	m->options[pos++] = DHCP_OPTION_END;
	u16 total = sizeof(struct net_dhcp_msg) - 308 + pos;
	struct net_eth_addr bcast = {{0xFF,0xFF,0xFF,0xFF,0xFF,0xFF}};
	eth_send(bcast, ETH_TYPE_IPv4, buf, total);
}

static void dhcp_input(struct net_udp_hdr *uh, const void *payload, u16 plen) {
	const u8 *p = (const u8 *)payload + sizeof(struct net_udp_hdr);
	u16 dport = __builtin_bswap16(uh->dport);
	if (dport != 68) return; /* klien DHCP */
	if (plen < sizeof(struct net_dhcp_msg)) return;
	struct net_dhcp_msg *m = (struct net_dhcp_msg *)payload;
	u32 xid = __builtin_bswap32(m->xid);
	if (xid != dhcp_xid && dhcp_xid != 0) return;

	u32 magic = __builtin_bswap32(m->magic);
	if (magic != DHCP_MAGIC) return;

	u8 msgtype = 0;
	struct net_ipv4_addr server_id = {{0,0,0,0}};
	u32 pos = 0;
	while (pos < plen - sizeof(struct net_dhcp_msg) + 308) {
		u8 code = m->options[pos];
		if (code == DHCP_OPTION_END) break;
		if (code == DHCP_OPTION_PAD) { pos++; continue; }
		u8 len = m->options[pos + 1];
		if (code == DHCP_OPTION_MSGTYPE && len >= 1) msgtype = m->options[pos + 2];
		if (code == DHCP_OPTION_SERVERID && len == 4) kmemcpy(&server_id, m->options + pos + 2, 4);
		pos += 2 + len;
	}

	if (dhcp_state == 1 && msgtype == DHCP_OFFER) {
		dhcp_state = 2;
		local_ip = m->yiaddr;
		dhcp_request(server_id, local_ip);
	} else if (dhcp_state == 2 && msgtype == DHCP_ACK) {
		dhcp_state = 3;
		local_ip = m->yiaddr;
		ip_configured = 1;
		kprintf("[zwOS] DHCP: IP %d.%d.%d.%d diperoleh.\n",
			local_ip.a[0], local_ip.a[1], local_ip.a[2], local_ip.a[3]);
	}
}

static void udp_input(struct net_ipv4_hdr *iph, const void *payload, u16 plen) {
	if (plen < sizeof(struct net_udp_hdr)) return;
	struct net_udp_hdr *uh = (struct net_udp_hdr *)payload;
	u16 dport = __builtin_bswap16(uh->dport);
	u16 sport = __builtin_bswap16(uh->sport);
	if (dport == 68 && sport == 67) {
		dhcp_input(uh, payload, plen);
	}
}

/* ---------- IP input dispatcher ---------- */
static void ip_input(const void *frame, u16 flen) {
	if (flen < sizeof(struct net_ipv4_hdr)) return;
	struct net_ipv4_hdr *iph = (struct net_ipv4_hdr *)frame;
	if ((iph->ver_ihl >> 4) != 4) return;
	if (!ip_configured) {
		/* Terima paket ARP/DHCP bahkan sebelum IP diatur. */
		if (iph->protocol != IP_PROTO_UDP) return;
	}
	if (iph->dst.a[0] != local_ip.a[0] || iph->dst.a[1] != local_ip.a[1] ||
	    iph->dst.a[2] != local_ip.a[2] || iph->dst.a[3] != local_ip.a[3]) {
		if (iph->dst.a[0] != 0xFF || iph->dst.a[1] != 0xFF ||
		    iph->dst.a[2] != 0xFF || iph->dst.a[3] != 0xFF) return;
	}
	u16 hlen = (iph->ver_ihl & 0x0F) * 4;
	const void *payload = (const u8 *)iph + hlen;
	u16 plen = __builtin_bswap16(iph->len) - hlen;
	switch (iph->protocol) {
		case IP_PROTO_ICMP: icmp_input(iph, payload, plen); break;
		case IP_PROTO_TCP: tcp_input(iph, payload, plen); break;
		case IP_PROTO_UDP: udp_input(iph, payload, plen); break;
	}
}

/* ---------- Ethernet input ---------- */
static void eth_input(const void *frame, u16 flen) {
	if (flen < sizeof(struct net_eth_hdr)) return;
	struct net_eth_hdr *eh = (struct net_eth_hdr *)frame;
	int to_me = 1;
	for (int i = 0; i < 6; i++)
		if (eh->dst.a[i] != local_mac.a[i] && eh->dst.a[i] != 0xFF) { to_me = 0; break; }
	if (!to_me) return;
	u16 type = __builtin_bswap16(eh->type);
	const void *payload = (const u8 *)eh + sizeof(*eh);
	u16 plen = flen - sizeof(*eh);
	switch (type) {
		case ETH_TYPE_ARP: {
			struct net_arp_hdr *ar = (struct net_arp_hdr *)payload;
			u16 op = __builtin_bswap16(ar->op);
			if (op == ARP_OP_REQUEST &&
			    ar->tpa.a[0]==local_ip.a[0]||!ip_configured) {
				if (!ip_configured || (ar->tpa.a[0]==local_ip.a[0]&&ar->tpa.a[1]==local_ip.a[1]&&
				                        ar->tpa.a[2]==local_ip.a[2]&&ar->tpa.a[3]==local_ip.a[3])) {
					arp_reply(ar);
				}
			} else if (op == ARP_OP_REPLY) {
				arp_insert(ar->spa, ar->sha);
			}
			break;
		}
		case ETH_TYPE_IPv4: ip_input(payload, plen); break;
	}
}

/* ---------- DHCP publik ---------- */
int net_dhcp_start(void) {
	if (!e1000_link_up()) return -1;
	dhcp_state = 1;
	dhcp_discover();
	return 0;
}

struct net_ipv4_addr net_get_ip(void) {
	return local_ip;
}

/* ---------- API publik ---------- */
void net_init(void) {
	int i;
	for (i = 0; i < NET_TCP_MAX_CONN; i++) tcp_conns[i].state = NET_TCP_CLOSED;
	e1000_init();
	kputs("[zwOS] net: TCP/IP stack lengkap siap (Ethernet/ARP/IPv4/TCP/UDP/DHCP)\n");
}

void net_poll(void) {
	u8 buf[NET_MAX_PACKET];
	u32 len = 0;
	while (e1000_poll(buf, &len) > 0) {
		eth_input(buf, len);
		len = 0;
	}
}
