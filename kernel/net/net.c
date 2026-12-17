/*
 * zwOS - kernel/net/net.c
 * Stack TCP/IP minimal (Ethernet/ARP/IPv4/TCP) + klien HTTP.
 * Diimplementasikan untuk bekerja dengan driver e1000 (MMIO/deskriptor
 * RX/TX). Jika e1000 belum siap, stack tetap terstruktur dan siap diisi.
 */

#include "net.h"
#include "../e1000.h"
#include "kernel.h"

/* ---------- Konfigurasi lokal (dummy, disesuaikan nanti via DHCP) ---------- */
static struct net_eth_addr local_mac = {{0x52, 0x54, 0x00, 0x12, 0x34, 0x56}};
static struct net_ipv4_addr local_ip = {{10, 0, 2, 15}};
static struct net_ipv4_addr gateway_ip = {{10, 0, 2, 1}};
static struct net_ipv4_addr dns_ip = {{8, 8, 8, 8}};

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
	/* e1000 driver akan diisi penuhnya di sini. */
	if (e1000_send(frame, len) < 0) return -1;
	return 0;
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

/* ---------- ICMP ---------- */
struct net_icmp_hdr {
	u8 type, code;
	u16 checksum;
	u16 id, seq;
} __attribute__((packed));
#define ICMP_ECHO_REPLY 0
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
#define TCP_FLAG_SYN  0x02
#define TCP_FLAG_ACK  0x10
#define TCP_FLAG_PSH  0x18
#define TCP_FLAG_FIN  0x01
#define TCP_FLAG_RST  0x04

/* ---------- Tabel ARP sederhana (IP -> MAC) ---------- */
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
	h->dst = dst; h->src = local_mac; h->type = type;
	kmemcpy(buf + 14, payload, plen);
	return net_send_frame(buf, 14 + plen);
}

/* ---------- ARP input/output ---------- */
static void arp_request(struct net_ipv4_addr tip) {
	struct net_arp_hdr a;
	kmemset(&a, 0, sizeof(a));
	a.htype = 1; a.ptype = 0x0008; a.hlen = 6; a.plen = 4;
	a.op = ARP_OP_REQUEST;
	a.sha = local_mac; a.spa = local_ip;
	a.tha = (struct net_eth_addr){{0,0,0,0,0,0}}; a.tpa = tip;
	/* broadcast */
	struct net_eth_addr bcast = {{0xFF,0xFF,0xFF,0xFF,0xFF,0xFF}};
	eth_send(bcast, ETH_TYPE_ARP, &a, sizeof(a));
}
static void arp_reply(struct net_arp_hdr *req) {
	struct net_arp_hdr a;
	kmemset(&a, 0, sizeof(a));
	a.htype = 1; a.ptype = 0x0008; a.hlen = 6; a.plen = 4;
	a.op = ARP_OP_REPLY;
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
	if (!dm) { arp_request(dst); return -1; } /* tunggu ARP */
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
		if (plen > (u16)sizeof(struct net_icmp_hdr)) {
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
	/* pseudo-header */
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
	u8 flags = th->flags;

	struct net_tcp_conn *c = tcp_find_conn(iph->src, sport, dport);
	if (!c) {
		/* SYN masuk ke port listen? Tidak mendengarkan; kirim RST. */
		if (flags & TCP_FLAG_SYN) {
			/* buat conn temporer untuk RST */
			struct net_tcp_conn tmp; kmemset(&tmp, 0, sizeof(tmp));
			tmp.rip = iph->src; tmp.rport = sport; tmp.lport = dport;
			tmp.seq = 0; tmp.ack = seq + 1;
			tcp_send_segment(&tmp, TCP_FLAG_RST | TCP_FLAG_ACK, 0, 0);
		}
		return;
	}

	if (flags & TCP_FLAG_SYN) {
		c->state = NET_TCP_SYN_SENT;
		c->ack = seq + 1;
		tcp_send_segment(c, TCP_FLAG_ACK, 0, 0);
		if (flags & TCP_FLAG_ACK) c->state = NET_TCP_ESTABLISHED;
	}
	if (flags & TCP_FLAG_ACK) {
		c->ack = seq + ((plen - (th->offset_res >> 4) * 4) > 0 ? (plen - (th->offset_res >> 4) * 4) : 0);
		if (c->state == NET_TCP_SYN_SENT) c->state = NET_TCP_ESTABLISHED;
	}
	/* Data masuk. */
	int hlen = (th->offset_res >> 4) * 4;
	const void *data = (const u8 *)payload + hlen;
	int dlen = plen - hlen;
	if (dlen > 0 && c->rx_len + dlen <= NET_MAX_PACKET) {
		kmemcpy(c->rx_buf + c->rx_len, data, dlen);
		c->rx_len += dlen;
	}
	if (flags & TCP_FLAG_FIN) {
		c->done = 1;
		tcp_send_segment(c, TCP_FLAG_ACK, 0, 0);
	}
}

int net_tcp_connect(struct net_tcp_conn *c, struct net_ipv4_addr rip, u16 port) {
	c->rip = rip; c->rport = port;
	c->state = NET_TCP_SYN_SENT;
	c->seq = 1000;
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

/* ---------- IP input dispatcher ---------- */
static void ip_input(const void *frame, u16 flen) {
	if (flen < sizeof(struct net_ipv4_hdr)) return;
	struct net_ipv4_hdr *iph = (struct net_ipv4_hdr *)frame;
	if ((iph->ver_ihl >> 4) != 4) return;
	if (iph->dst.a[0] != local_ip.a[0] || iph->dst.a[1] != local_ip.a[1] ||
	    iph->dst.a[2] != local_ip.a[2] || iph->dst.a[3] != local_ip.a[3]) return;
	u16 hlen = (iph->ver_ihl & 0x0F) * 4;
	const void *payload = (const u8 *)iph + hlen;
	u16 plen = __builtin_bswap16(iph->len) - hlen;
	switch (iph->protocol) {
		case IP_PROTO_ICMP: icmp_input(iph, payload, plen); break;
		case IP_PROTO_TCP: tcp_input(iph, payload, plen); break;
	}
}

/* ---------- Ethernet input ---------- */
static void eth_input(const void *frame, u16 flen) {
	if (flen < sizeof(struct net_eth_hdr)) return;
	struct net_eth_hdr *eh = (struct net_eth_hdr *)frame;
	/* Hanya proses jika dituju ke mac kita atau broadcast. */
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
			    ar->tpa.a[0]==local_ip.a[0]&&ar->tpa.a[1]==local_ip.a[1]&&
			    ar->tpa.a[2]==local_ip.a[2]&&ar->tpa.a[3]==local_ip.a[3]) {
				arp_reply(ar);
			} else if (op == ARP_OP_REPLY) {
				arp_insert(ar->spa, ar->sha);
			}
			break;
		}
		case ETH_TYPE_IPv4: ip_input(payload, plen); break;
	}
}

/* ---------- API publik ---------- */
void net_init(void) {
	int i;
	for (i = 0; i < NET_TCP_MAX_CONN; i++) tcp_conns[i].state = NET_TCP_CLOSED;
	e1000_init();
	kputs("[zwOS] net: TCP/IP stack siap (IPv4/ARP/TCP minimal)\n");
}

void net_poll(void) {
	u8 buf[NET_MAX_PACKET];
	u32 len = 0;
	while (e1000_poll(buf, &len) > 0) {
		eth_input(buf, len);
		len = 0;
	}
}
