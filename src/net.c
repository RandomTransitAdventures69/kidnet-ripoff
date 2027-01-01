#include "net.h"

#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <netdb.h>
#include <signal.h>
#include <stdint.h>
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
    size_t host_len;
    size_t k;
    unsigned long port_num = 0UL;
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
    for (k = 0U; url[k] != '\0'; k++) {
        unsigned char c = (unsigned char)url[k];
        if (c <= 0x20U || c == 0x7FU) {
            kn_error_set(err, "URL must not contain whitespace or control characters");
            return false;
        }
    }
    slash = strchr(p, '/');
    host_len = slash != NULL ? (size_t)(slash - p) : strlen(p);
    if (host_len == 0U || host_len >= host_size) {
        kn_error_set(err, "URL host is missing or too long");
        return false;
    }
    memcpy(host, p, host_len);
    host[host_len] = '\0';
    if (strchr(host, '@') != NULL || strchr(host, '?') != NULL || strchr(host, '#') != NULL) {
        kn_error_set(err, "Invalid characters in URL host");
        return false;
    }

    if (host[0] == '[') {
        /* Bracketed IPv6 literal, e.g. http://[::1]:8080/path */
        char *close_br = strchr(host, ']');
        char *after;
        if (close_br == NULL) {
            kn_error_set(err, "Invalid IPv6 URL host");
            return false;
        }
        after = close_br + 1;
        if (*after != '\0') {
            if (*after != ':') {
                kn_error_set(err, "Invalid characters after IPv6 URL host");
                return false;
            }
            if (kn_snprintf(port, port_size, "%s", after + 1) < 0) {
                kn_error_set(err, "URL port is invalid");
                return false;
            }
        }
        memmove(host, host + 1, (size_t)(close_br - (host + 1)));
        host[close_br - host - 1] = '\0';
    } else {
        char *colon = strrchr(host, ':');
        if (colon != NULL) {
            if (memchr(host, ':', (size_t)(colon - host)) != NULL) {
                kn_error_set(err, "IPv6 URL addresses must be enclosed in brackets");
                return false;
            }
            if (kn_snprintf(port, port_size, "%s", colon + 1) < 0) {
                kn_error_set(err, "URL port is invalid");
                return false;
            }
            *colon = '\0';
        }
    }
    if (host[0] == '\0' || port[0] == '\0') {
        kn_error_set(err, "URL host or port is missing");
        return false;
    }
    for (k = 0U; port[k] != '\0'; k++) {
        if (!isdigit((unsigned char)port[k])) {
            kn_error_set(err, "URL port must be numeric");
            return false;
        }
        port_num = port_num * 10UL + (unsigned long)(port[k] - '0');
        if (port_num > 65535UL) {
            kn_error_set(err, "URL port must be between 1 and 65535");
            return false;
        }
    }
    if (port_num == 0UL) {
        kn_error_set(err, "URL port must be between 1 and 65535");
        return false;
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

/* Read-only scan of response header lines (between first CRLF and header_end)
 * for a case-insensitive header field name. Trims leading/trailing OWS. */
static bool kn_find_header_value(const char *headers, const char *end, const char *lower_name,
                                 char *out, size_t out_size, KnError *err) {
    size_t name_len = strlen(lower_name);
    const char *p = headers;
    out[0] = '\0';
    while (p < end) {
        const char *eol = NULL;
        const char *q;
        const char *colon = NULL;
        size_t raw_len;
        for (q = p; q + 1 < end; q++) {
            if (q[0] == '\r' && q[1] == '\n') {
                eol = q;
                break;
            }
        }
        if (eol == NULL || eol == p) {
            break;
        }
        for (q = p; q < eol; q++) {
            if (*q == ':') {
                colon = q;
                break;
            }
        }
        if (colon != NULL && (size_t)(colon - p) == name_len) {
            bool match = true;
            size_t i;
            for (i = 0U; i < name_len; i++) {
                if (tolower((unsigned char)p[i]) != (unsigned char)lower_name[i]) {
                    match = false;
                    break;
                }
            }
            if (match) {
                const char *v = colon + 1;
                const char *vend = eol;
                while (v < vend && (*v == ' ' || *v == '\t')) v++;
                while (vend > v && (vend[-1] == ' ' || vend[-1] == '\t')) vend--;
                raw_len = (size_t)(vend - v);
                if (raw_len >= out_size) {
                    kn_error_set(err, "HTTP response header value is too long");
                    return false;
                }
                memcpy(out, v, raw_len);
                out[raw_len] = '\0';
                return true;
            }
        }
        p = eol + 2;
    }
    return false;
}

static bool kn_header_has_token(const char *value, const char *token_lower) {
    size_t token_len = strlen(token_lower);
    const char *p = value;
    while (*p != '\0') {
        const char *start;
        const char *end;
        size_t i;
        while (*p == ' ' || *p == '\t' || *p == ',') p++;
        start = p;
        while (*p != '\0' && *p != ',') p++;
        end = p;
        while (end > start && (end[-1] == ' ' || end[-1] == '\t')) end--;
        if ((size_t)(end - start) == token_len) {
            bool eq = true;
            for (i = 0U; i < token_len; i++) {
                if (tolower((unsigned char)start[i]) != (unsigned char)token_lower[i]) {
                    eq = false;
                    break;
                }
            }
            if (eq) return true;
        }
    }
    return false;
}

static bool kn_parse_content_length(const char *value, size_t *out, KnError *err) {
    size_t n = 0U;
    size_t i;
    if (value[0] == '\0') {
        kn_error_set(err, "Invalid Content-Length header");
        return false;
    }
    for (i = 0U; value[i] != '\0'; i++) {
        unsigned int d;
        if (!isdigit((unsigned char)value[i])) {
            kn_error_set(err, "Invalid Content-Length header");
            return false;
        }
        d = (unsigned int)(value[i] - '0');
        if (n > (SIZE_MAX - (size_t)d) / 10U) {
            kn_error_set(err, "Content-Length is too large");
            return false;
        }
        n = n * 10U + (size_t)d;
    }
    *out = n;
    return true;
}

typedef enum {
    KN_CHUNK_SIZE_LINE = 0,
    KN_CHUNK_DATA,
    KN_CHUNK_DATA_CRLF,
    KN_CHUNK_TRAILERS,
    KN_CHUNK_DONE,
    KN_CHUNK_ERROR
} KnChunkStateKind;

typedef struct {
    KnChunkStateKind state;
    size_t raw_pos;   /* index in raw body of next unread byte */
    size_t out_len;   /* index in body where next decoded byte goes; always <= raw_pos */
    size_t chunk_rem; /* data bytes still required for the current chunk */
} KnChunkDecoder;

/* Incrementally decode RFC 9112 chunked framing in place. Raw bytes at
 * [raw_pos, raw_avail) have not been consumed yet; decoded bytes are compacted
 * to [0, out_len), which never overwrites unread raw bytes. */
static void kn_chunk_consume(KnChunkDecoder *dec, char *raw, size_t raw_avail,
                             size_t out_cap, KnError *err) {
    if (dec->state == KN_CHUNK_DONE || dec->state == KN_CHUNK_ERROR) return;
    while (dec->raw_pos < raw_avail) {
        if (dec->state == KN_CHUNK_SIZE_LINE) {
            /* Scan for CRLF from raw_pos without consuming partial line. */
            size_t i = dec->raw_pos;
            bool found = false;
            while (i + 1U < raw_avail) {
                if (raw[i] == '\r') {
                    if (raw[i + 1U] != '\n') {
                        dec->state = KN_CHUNK_ERROR;
                        kn_error_set(err, "Malformed HTTP chunk size line");
                        return;
                    }
                    found = true;
                    break;
                }
                if (raw[i] == '\n') {
                    dec->state = KN_CHUNK_ERROR;
                    kn_error_set(err, "Malformed HTTP chunk size line");
                    return;
                }
                i++;
            }
            if (!found) {
                if (raw_avail - dec->raw_pos > 1024U) {
                    dec->state = KN_CHUNK_ERROR;
                    kn_error_set(err, "HTTP chunk size line is too long");
                }
                return;
            }
            {
                size_t line_start = dec->raw_pos;
                size_t token_end = line_start;
                size_t line_end = i;
                size_t val = 0U;
                bool have_hex = false;
                /* Allow chunk extension after ';' or trailing BWS. */
                for (token_end = line_start; token_end < line_end; token_end++) {
                    if (raw[token_end] == ';') break;
                }
                while (token_end > line_start && (raw[token_end - 1U] == ' ' || raw[token_end - 1U] == '\t')) {
                    token_end--;
                }
                for (i = line_start; i < token_end; i++) {
                    unsigned char c = (unsigned char)raw[i];
                    unsigned int d;
                    if (c >= '0' && c <= '9') d = (unsigned int)(c - '0');
                    else if (c >= 'a' && c <= 'f') d = (unsigned int)(c - 'a' + 10);
                    else if (c >= 'A' && c <= 'F') d = (unsigned int)(c - 'A' + 10);
                    else {
                        dec->state = KN_CHUNK_ERROR;
                        kn_error_set(err, "Malformed HTTP chunk size");
                        return;
                    }
                    if (val > (out_cap - (size_t)d) / 16U) {
                        dec->state = KN_CHUNK_ERROR;
                        kn_error_set(err, "HTTP chunk size is too large");
                        return;
                    }
                    val = val * 16U + (size_t)d;
                    have_hex = true;
                }
                if (!have_hex) {
                    dec->state = KN_CHUNK_ERROR;
                    kn_error_set(err, "Empty HTTP chunk size");
                    return;
                }
                dec->raw_pos = line_end + 2U;
                if (val == 0U) {
                    dec->state = KN_CHUNK_TRAILERS;
                } else {
                    if (val >= out_cap || dec->out_len >= out_cap - val) {
                        dec->state = KN_CHUNK_ERROR;
                        kn_error_set(err, "HTTP response is too large for the buffer");
                        return;
                    }
                    dec->chunk_rem = val;
                    dec->state = KN_CHUNK_DATA;
                }
            }
        } else if (dec->state == KN_CHUNK_DATA) {
            size_t avail_data = raw_avail - dec->raw_pos;
            size_t n = avail_data < dec->chunk_rem ? avail_data : dec->chunk_rem;
            if (n > 0U) {
                memmove(raw + dec->out_len, raw + dec->raw_pos, n);
                dec->out_len += n;
                dec->raw_pos += n;
                dec->chunk_rem -= n;
            }
            if (dec->chunk_rem == 0U) {
                dec->state = KN_CHUNK_DATA_CRLF;
            } else {
                return; /* need more body bytes */
            }
        } else if (dec->state == KN_CHUNK_DATA_CRLF) {
            if (raw_avail - dec->raw_pos < 2U) return;
            if (raw[dec->raw_pos] != '\r' || raw[dec->raw_pos + 1U] != '\n') {
                dec->state = KN_CHUNK_ERROR;
                kn_error_set(err, "Missing CRLF after HTTP chunk data");
                return;
            }
            dec->raw_pos += 2U;
            dec->state = KN_CHUNK_SIZE_LINE;
        } else if (dec->state == KN_CHUNK_TRAILERS) {
            /* Trailer section ends with an empty line (CRLF), i.e. an
             * immediate CRLF or a sequence of header lines + CRLF. */
            if (raw_avail - dec->raw_pos < 2U) return;
            if (raw[dec->raw_pos] == '\r' && raw[dec->raw_pos + 1U] == '\n') {
                dec->raw_pos += 2U;
                dec->state = KN_CHUNK_DONE;
                return;
            }
            {
                size_t i = dec->raw_pos;
                bool done_found = false;
                while (i + 1U < raw_avail) {
                    if (raw[i] == '\r' && raw[i + 1U] == '\n') {
                        if (i == dec->raw_pos) {
                            dec->raw_pos += 2U;
                            dec->state = KN_CHUNK_DONE;
                            return;
                        }
                        if (i + 3U < raw_avail && raw[i + 2U] == '\r' && raw[i + 3U] == '\n') {
                            dec->raw_pos = i + 4U;
                            dec->state = KN_CHUNK_DONE;
                            done_found = true;
                            break;
                        }
                    }
                    i++;
                }
                if (done_found) return;
                if (raw_avail - dec->raw_pos > 65536U) {
                    dec->state = KN_CHUNK_ERROR;
                    kn_error_set(err, "HTTP trailer section is too large");
                    return;
                }
                return;
            }
        } else {
            return;
        }
    }
}

static void kn_parse_content_type(char *headers, char *end, char *out, size_t out_size) {
    char *p = headers;
    out[0] = '\0';
    while (p < end) {
        char *eol = strstr(p, "\r\n");
        size_t len;
        if (eol == NULL || eol > end) {
            break;
        }
        if (eol == p) {
            break;
        }
        *eol = '\0';
        len = (size_t)(eol - p);
        if (len >= 13U) {
            size_t pi;
            bool match = true;
            const char *name = "content-type:";
            for (pi = 0U; pi < 13U; pi++) {
                if (tolower((unsigned char)p[pi]) != name[pi]) {
                    match = false;
                    break;
                }
            }
            if (match) {
                const char *v = p + 13U;
                while (*v == ' ' || *v == '\t') v++;
                (void)kn_snprintf(out, out_size, "%s", v);
                *eol = '\r';
                return;
            }
        }
        *eol = '\r';
        p = eol + 2;
    }
}

bool kn_net_http_get(const char *url, char *body, size_t body_size, KnHttpResult *out, KnError *err) {
    char host[256];
    char port[16];
    char path[1024];
    char request[2048];
    char buffer[8192];
    struct addrinfo hints;
    struct addrinfo *res = NULL;
    struct addrinfo *rp = NULL;
    int fd = -1;
    int rc;
    ssize_t n = 0;
    size_t total = 0U;
    size_t header_end = 0U;
    bool have_header = false;
    bool is_https = false;
    bool use_chunked = false;
    bool have_content_length = false;
    size_t content_length = 0U;
    size_t expected_total = 0U;
    char content_type[128] = "";
    struct timeval tv;
    KnChunkDecoder chunk_dec;
    KnHttpResult tmp_result;
#ifdef MSG_NOSIGNAL
    int send_flags = MSG_NOSIGNAL;
#else
    int send_flags = 0;
#endif

    kn_error_clear(err);
    if (body == NULL || body_size == 0U || out == NULL) {
        kn_error_set(err, "Invalid HTTP buffer");
        return false;
    }
    body[0] = '\0';
    memset(&tmp_result, 0, sizeof(tmp_result));
    chunk_dec.state = KN_CHUNK_SIZE_LINE;
    chunk_dec.raw_pos = 0U;
    chunk_dec.out_len = 0U;
    chunk_dec.chunk_rem = 0U;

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
#ifdef SO_NOSIGPIPE
        {
            int one = 1;
            (void)setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
        }
#endif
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

    if (strchr(host, ':') != NULL) {
        rc = kn_snprintf(request, sizeof(request),
                         "GET %s HTTP/1.1\r\n"
                         "Host: [%s]:%s\r\n"
                         "User-Agent: KidNet-C17/1.0\r\n"
                         "Accept: application/json,text/plain,*/*\r\n"
                         "Connection: close\r\n"
                         "\r\n",
                         path, host, port);
    } else {
        rc = kn_snprintf(request, sizeof(request),
                         "GET %s HTTP/1.1\r\n"
                         "Host: %s:%s\r\n"
                         "User-Agent: KidNet-C17/1.0\r\n"
                         "Accept: application/json,text/plain,*/*\r\n"
                         "Connection: close\r\n"
                         "\r\n",
                         path, host, port);
    }
    if (rc < 0) {
        close(fd);
        kn_error_set(err, "Request is too large");
        return false;
    }

    {
        size_t req_len = strlen(request);
        size_t sent = 0U;
        while (sent < req_len) {
            ssize_t wn = send(fd, request + sent, req_len - sent, send_flags);
            if (wn < 0 && errno == EINTR) {
                continue;
            }
            if (wn <= 0) {
                close(fd);
                kn_error_set(err, "Unable to send HTTP request");
                return false;
            }
            sent += (size_t)wn;
        }
    }

    for (;;) {
        n = recv(fd, buffer, sizeof(buffer), 0);
        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n == 0) {
            break; /* orderly EOF */
        }
        if (n < 0) {
            close(fd);
            kn_error_setf(err, "Unable to read HTTP response", strerror(errno));
            return false;
        }
        if ((size_t)n >= body_size - total) {
            close(fd);
            kn_error_set(err, "HTTP response is too large for the buffer");
            return false;
        }
        memcpy(body + total, buffer, (size_t)n);
        total += (size_t)n;
        body[total] = '\0';
        if (!have_header) {
            char *hdr_end = strstr(body, "\r\n\r\n");
            if (hdr_end != NULL) {
                char te_val[256];
                char cl_val[64];
                bool have_te;
                bool have_cl;
                header_end = (size_t)(hdr_end - body) + 4U;
                have_header = true;
                have_te = kn_find_header_value(body, hdr_end, "transfer-encoding", te_val, sizeof(te_val), err);
                if (!have_te && err != NULL && err->message[0] != '\0') {
                    close(fd);
                    return false;
                }
                if (have_te && kn_header_has_token(te_val, "chunked")) {
                    use_chunked = true;
                } else {
                    have_cl = kn_find_header_value(body, hdr_end, "content-length", cl_val, sizeof(cl_val), err);
                    if (!have_cl && err != NULL && err->message[0] != '\0') {
                        close(fd);
                        return false;
                    }
                    if (have_cl) {
                        if (!kn_parse_content_length(cl_val, &content_length, err) ||
                            content_length >= body_size - header_end) {
                            if (err != NULL && err->message[0] == '\0') {
                                kn_error_set(err, "HTTP response is too large for the buffer");
                            }
                            close(fd);
                            return false;
                        }
                        have_content_length = true;
                        expected_total = header_end + content_length;
                    }
                }
            }
        }
        if (have_header) {
            if (use_chunked) {
                kn_chunk_consume(&chunk_dec, body + header_end, total - header_end,
                                 body_size - header_end, err);
                if (chunk_dec.state == KN_CHUNK_ERROR) {
                    close(fd);
                    return false;
                }
                if (chunk_dec.state == KN_CHUNK_DONE) {
                    break;
                }
            } else if (have_content_length && total >= expected_total) {
                break;
            }
        }
    }
    close(fd);
    if (!have_header || header_end > total) {
        kn_error_set(err, "Invalid HTTP response (missing header)");
        return false;
    }

    if (use_chunked) {
        /* Drive decoder once more in case EOF arrived with buffered bytes and
         * verify terminal chunk was received cleanly. */
        if (chunk_dec.state != KN_CHUNK_DONE) {
            kn_chunk_consume(&chunk_dec, body + header_end, total - header_end,
                             body_size - header_end, err);
        }
        if (chunk_dec.state == KN_CHUNK_ERROR) {
            return false;
        }
        if (chunk_dec.state != KN_CHUNK_DONE) {
            kn_error_set(err, "Incomplete chunked HTTP response");
            return false;
        }
        content_length = chunk_dec.out_len;
    } else if (have_content_length) {
        if (total < expected_total) {
            kn_error_set(err, "HTTP response body was truncated");
            return false;
        }
    } else {
        content_length = total - header_end;
    }

    {
        char *line_end = strstr(body, "\r\n");
        char *status_start;
        size_t status_num = 0U;
        size_t si;
        if (line_end == NULL || (size_t)(line_end - body) > header_end ||
            strncmp(body, "HTTP/", 5) != 0) {
            kn_error_set(err, "Invalid HTTP response status line");
            return false;
        }
        *line_end = '\0';
        status_start = strchr(body, ' ');
        if (status_start == NULL || !isdigit((unsigned char)status_start[1]) ||
            !isdigit((unsigned char)status_start[2]) || !isdigit((unsigned char)status_start[3]) ||
            (status_start[4] != '\0' && status_start[4] != ' ')) {
            kn_error_set(err, "Invalid HTTP response status line");
            return false;
        }
        for (si = 1U; si <= 3U; si++) {
            status_num = status_num * 10U + (size_t)(status_start[si] - '0');
        }
        tmp_result.status_code = (int)status_num;
        kn_parse_content_type(line_end + 2, body + header_end - 2, content_type, sizeof(content_type));
        memmove(body, body + header_end, content_length);
        body[content_length] = '\0';
        tmp_result.bytes_received = content_length;
        (void)kn_snprintf(tmp_result.content_type, sizeof(tmp_result.content_type), "%s", content_type);
    }
    *out = tmp_result;
    if (out->status_code < 200 || out->status_code >= 300) {
        kn_error_setf(err, "HTTP request failed with status %d", "");
        /* Format without trailing argument artifact. */
        {
            char msg[128];
            (void)kn_snprintf(msg, sizeof(msg), "HTTP request failed with status %d", out->status_code);
            kn_error_set(err, msg);
        }
        return false;
    }
    kn_error_clear(err);
    return true;
}
