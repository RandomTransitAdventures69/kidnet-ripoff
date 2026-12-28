#include "net.h"

#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <netdb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

static bool kn_parse_http_url(const char *url, char *host, size_t host_size, char *port, size_t port_size,
                              char *path, size_t path_size, bool *out_https, KnError *err) {
    const char *p;
    const char *slash;
    const char *colon;
    size_t host_len;
    if (url == NULL || host == NULL || port == NULL || path == NULL || out_https == NULL) {
        kn_error_set(err, "Invalid URL arguments");
        return false;
    }
    *out_https = false;
    if (strncmp(url, "http://", 7) == 0) {
        p = url + 7;
        (void)kn_snprintf(port, port_size, "80");
    } else if (strncmp(url, "https://", 8) == 0) {
        p = url + 8;
        (void)kn_snprintf(port, port_size, "443");
        *out_https = true;
    } else {
        kn_error_set(err, "Only http:// and https:// URLs are supported");
        return false;
    }
    slash = strchr(p, '/');
    host_len = slash != NULL ? (size_t)(slash - p) : strlen(p);
    if (host_len == 0U || host_len >= host_size) {
        kn_error_set(err, "URL host is missing or too long");
        return false;
    }
    memcpy(host, p, host_len);
    host[host_len] = '\0';
    colon = strchr(host, ':');
    if (colon != NULL) {
        size_t port_len = strlen(colon + 1);
        if (port_len == 0U || port_len >= port_size) {
            kn_error_set(err, "URL port is invalid");
            return false;
        }
        (void)kn_snprintf(port, port_size, "%s", colon + 1);
        /* truncate host at colon */
        ((char *)memchr(host, ':', host_len))[0] = '\0';
        if (host[0] == '\0') {
            kn_error_set(err, "URL host is missing");
            return false;
        }
    }
    if (slash != NULL) {
        if (kn_snprintf(path, path_size, "%s", slash) < 0) {
            kn_error_set(err, "URL path is too long");
            return false;
        }
    } else {
        (void)kn_snprintf(path, path_size, "/");
    }
    return true;
}

bool kn_net_http_get(const char *url, char *body, size_t body_size, KnHttpResult *out, KnError *err) {
    char host[256];
    char port[16];
    char path[1024];
    char request[1536];
    char buffer[4096];
    struct addrinfo hints;
    struct addrinfo *res = NULL;
    struct addrinfo *rp = NULL;
    int fd = -1;
    int rc;
    ssize_t n;
    size_t total = 0U;
    size_t header_end = 0U;
    bool have_header = false;
    bool is_https = false;
    struct timeval tv;

    if (body == NULL || body_size == 0U || out == NULL) {
        kn_error_set(err, "Invalid HTTP buffer");
        return false;
    }
    body[0] = '\0';
    out->status_code = 0;
    out->bytes_received = 0U;
    out->content_type[0] = '\0';

    if (!kn_parse_http_url(url, host, sizeof(host), port, sizeof(port), path, sizeof(path), &is_https, err)) {
        return false;
    }
    if (is_https) {
        kn_error_set(err, "HTTPS is not supported by the built-in C networking client; use an http:// URL or import a local file");
        return false;
    }

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    rc = getaddrinfo(host, port, &hints, &res);
    if (rc != 0) {
        kn_error_setf(err, "DNS lookup failed", gai_strerror(rc));
        return false;
    }
    for (rp = res; rp != NULL; rp = rp->ai_next) {
        fd = socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
        if (fd < 0) {
            continue;
        }
        tv.tv_sec = 10;
        tv.tv_usec = 0;
        (void)setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        (void)setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
        if (connect(fd, rp->ai_addr, rp->ai_addrlen) == 0) {
            break;
        }
        close(fd);
        fd = -1;
    }
    freeaddrinfo(res);
    if (fd < 0) {
        kn_error_setf(err, "Unable to connect", host);
        return false;
    }

    if (kn_snprintf(request, sizeof(request),
                    "GET %s HTTP/1.1\r\n"
                    "Host: %s\r\n"
                    "User-Agent: KidNet-C17/1.0\r\n"
                    "Accept: application/json,text/plain,*/*\r\n"
                    "Connection: close\r\n"
                    "\r\n",
                    path, host) < 0) {
        close(fd);
        kn_error_set(err, "Request is too large");
        return false;
    }

    {
        size_t req_len = strlen(request);
        size_t sent = 0U;
        while (sent < req_len) {
            ssize_t wn = send(fd, request + sent, req_len - sent, 0);
            if (wn <= 0) {
                close(fd);
                kn_error_set(err, "Unable to send HTTP request");
                return false;
            }
            sent += (size_t)wn;
        }
    }

    while ((n = recv(fd, buffer, sizeof(buffer), 0)) > 0) {
        size_t space;
        size_t to_copy;
        out->bytes_received += (size_t)n;
        if (total + 1U >= body_size) {
            /* Keep draining? no, just stop and report truncation. */
            close(fd);
            kn_error_set(err, "HTTP response is too large for the buffer");
            return false;
        }
        space = body_size - 1U - total;
        to_copy = (size_t)n < space ? (size_t)n : space;
        memcpy(body + total, buffer, to_copy);
        total += to_copy;
        body[total] = '\0';
        if (!have_header) {
            char *hdr_end = strstr(body, "\r\n\r\n");
            if (hdr_end != NULL) {
                have_header = true;
                header_end = (size_t)(hdr_end - body) + 4U;
            }
        }
    }
    close(fd);
    if (n < 0 && errno != 0 && total == 0U) {
        kn_error_setf(err, "Unable to read HTTP response", strerror(errno));
        return false;
    }

    if (!have_header) {
        kn_error_set(err, "Invalid HTTP response (missing header)");
        return false;
    }
    {
        char *line_end = strstr(body, "\r\n");
        char *status_start;
        char *body_start = body + header_end;
        size_t body_len;
        if (line_end == NULL) {
            kn_error_set(err, "Invalid HTTP response status line");
            return false;
        }
        *line_end = '\0';
        status_start = strchr(body, ' ');
        if (status_start == NULL) {
            kn_error_set(err, "Invalid HTTP response status line");
            return false;
        }
        out->status_code = atoi(status_start + 1);
        /* parse content-type */
        {
            char *p = line_end + 2;
            while (*p != '\0' && p < body_start) {
                char *eol = strstr(p, "\r\n");
                size_t nlen;
                if (eol == NULL) break;
                if (eol == p) break;
                *eol = '\0';
                nlen = strlen(p);
                if (nlen >= 13U) {
                    char prefix[14];
                    size_t pi;
                    for (pi = 0U; pi < 13U; pi++) {
                        prefix[pi] = (char)tolower((unsigned char)p[pi]);
                    }
                    prefix[13] = '\0';
                    if (strcmp(prefix, "content-type:") == 0) {
                        const char *v = p + 13;
                        while (*v == ' ') v++;
                        (void)kn_snprintf(out->content_type, sizeof(out->content_type), "%s", v);
                    }
                }
                *eol = '\r';
                p = eol + 2;
            }
        }
        /* move body to front */
        body_len = strlen(body_start);
        memmove(body, body_start, body_len + 1U);
        out->bytes_received = body_len;
    }
    if (out->status_code < 200 || out->status_code >= 300) {
        char msg[128];
        (void)kn_snprintf(msg, sizeof(msg), "HTTP request failed with status %d", out->status_code);
        kn_error_set(err, msg);
        return false;
    }
    kn_error_clear(err);
    return true;
}
