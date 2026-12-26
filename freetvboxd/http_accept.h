#ifndef FREETVBOX_HTTP_ACCEPT_H
#define FREETVBOX_HTTP_ACCEPT_H

#include <stddef.h>

#define HTTP_ACCEPT_LOG_INTERVAL_MS 60000
#define HTTP_ACCEPT_NETWORK_PAUSE_MS 10
#define HTTP_ACCEPT_SHORT_PAUSE_MS 100
#define HTTP_ACCEPT_LONG_PAUSE_MS 1000
#define HTTP_ACCEPT_UNLISTED_LIMIT 30

typedef void (*http_accept_start)(int client);

int http_accept_loop(int listener, http_accept_start start);
int http_accept_gives_up(int error, int unlisted_in_a_row);
int http_accept_pause_ms(int error);
int http_read_headers(int client, char *buffer, size_t limit, int deadline_ms);

#endif
