#ifndef KIDNET_NET_H
#define KIDNET_NET_H

#include <stdbool.h>
#include <stddef.h>

#include "util.h"

typedef struct {
    int status_code;
    size_t bytes_received;
    char content_type[128];
} KnHttpResult;

bool kn_net_http_get(const char *url, char *body, size_t body_size, KnHttpResult *out, KnError *err);

#endif
