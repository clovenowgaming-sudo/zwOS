/*
 * zwOS - kernel/net/tls.h
 * Wrapper mbedTLS untuk soket TLS (HTTPS).
 * Diaktifkan ketika ZWOS_USE_MBEDTLS didefinisikan saat kompilasi.
 */

#ifndef ZWOS_TLS_H
#define ZWOS_TLS_H

#include "net.h"

/* Buka soket TCP ke IP:port. Mengembalikan deskriptor (indeks internal). */
int tls_tcp_open(struct net_ipv4_addr *ip, u16 port);

/* Lakukan TLS handshake dengan host (SNI). */
int tls_handshake(int sockfd, const char *host);

/* Kirim / terima data melalui soket TLS. */
int tls_send(int sockfd, const u8 *buf, u32 len);
int tls_recv(int sockfd, u8 *buf, u32 len);

/* Tutup soket TLS. */
void tls_close(int sockfd);

#endif /* ZWOS_TLS_H */
