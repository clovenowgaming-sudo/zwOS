/*
 * zwOS - kernel/net/http.h
 * Deklarasi klien HTTP dan helper string untuk modul jaringan.
 */

#ifndef ZWOS_HTTP_H
#define ZWOS_HTTP_H

#include "net.h"

void http_parse_url(const char *url, struct net_http_req *req);

/* Helper string (diekspor agar dapat digunakan tls.c). */
u32 http_strlen(const char *s);
void http_strcpy(char *dst, const char *src);
int http_append(char *dst, u32 max, const char *src);

#endif /* ZWOS_HTTP_H */
