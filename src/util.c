#include "util.h"

#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define KN_JSON_MAX_DEPTH 64

void kn_error_set(KnError *err, const char *msg) {
    if (err == NULL) {
        return;
    }
    err->ok = false;
    if (msg == NULL) {
        err->message[0] = '\0';
        return;
    }
    (void)kn_snprintf(err->message, sizeof(err->message), "%s", msg);
}

void kn_error_clear(KnError *err) {
    if (err == NULL) {
        return;
    }
    err->ok = true;
    err->message[0] = '\0';
}

void kn_error_setf(KnError *err, const char *prefix, const char *detail) {
    if (err == NULL) {
        return;
    }
    err->ok = false;
    if (prefix == NULL) {
        prefix = "Error";
    }
    if (detail == NULL) {
        detail = "unknown";
    }
    (void)kn_snprintf(err->message, sizeof(err->message), "%s: %s", prefix, detail);
}

char *kn_strdup(const char *s) {
    size_t len;
    char *copy;
    if (s == NULL) {
        return NULL;
    }
    len = strlen(s);
    copy = (char *)malloc(len + 1U);
    if (copy == NULL) {
        return NULL;
    }
    memcpy(copy, s, len + 1U);
    return copy;
}

char *kn_strndup(const char *s, size_t n) {
    size_t len;
    char *copy;
    if (s == NULL) {
        return NULL;
    }
    len = 0U;
    while (len < n && s[len] != '\0') {
        len++;
    }
    copy = (char *)malloc(len + 1U);
    if (copy == NULL) {
        return NULL;
    }
    memcpy(copy, s, len);
    copy[len] = '\0';
    return copy;
}

int kn_snprintf(char *dst, size_t dst_size, const char *fmt, ...) {
    va_list args;
    int n;
    if (dst == NULL || dst_size == 0U || fmt == NULL) {
        return -1;
    }
    va_start(args, fmt);
    n = vsnprintf(dst, dst_size, fmt, args);
    va_end(args);
    if (n < 0 || (size_t)n >= dst_size) {
        dst[dst_size - 1U] = '\0';
        return -1;
    }
    return n;
}

bool kn_streq(const char *a, const char *b) {
    if (a == NULL || b == NULL) {
        return a == b;
    }
    return strcmp(a, b) == 0;
}

void kn_trim(char *s) {
    size_t start = 0U;
    size_t len;
    size_t end;
    if (s == NULL) {
        return;
    }
    len = strlen(s);
    while (s[start] != '\0' && isspace((unsigned char)s[start])) {
        start++;
    }
    end = len;
    while (end > start && isspace((unsigned char)s[end - 1U])) {
        end--;
    }
    if (start > 0U) {
        memmove(s, s + start, end - start);
    }
    s[end - start] = '\0';
}

bool kn_path_is_dir(const char *path) {
    struct stat st;
    if (path == NULL || stat(path, &st) != 0) {
        return false;
    }
    return S_ISDIR(st.st_mode);
}

bool kn_path_is_file(const char *path) {
    struct stat st;
    if (path == NULL || stat(path, &st) != 0) {
        return false;
    }
    return S_ISREG(st.st_mode);
}

bool kn_mkdir_p(const char *path) {
    char tmp[KN_MAX_PATH];
    size_t len;
    size_t i;
    if (path == NULL || path[0] == '\0') {
        return false;
    }
    if (kn_snprintf(tmp, sizeof(tmp), "%s", path) < 0) {
        return false;
    }
    len = strlen(tmp);
    if (len == 0U) {
        return false;
    }
    while (len > 1U && tmp[len - 1U] == '/') {
        tmp[--len] = '\0';
    }
    for (i = 1U; tmp[i] != '\0'; i++) {
        if (tmp[i] == '/') {
            tmp[i] = '\0';
            if (!kn_path_is_dir(tmp)) {
                if (mkdir(tmp, 0700) != 0 && errno != EEXIST) {
                    return false;
                }
            }
            tmp[i] = '/';
        }
    }
    if (!kn_path_is_dir(tmp)) {
        if (mkdir(tmp, 0700) != 0 && errno != EEXIST) {
            return false;
        }
    }
    return kn_path_is_dir(tmp);
}

bool kn_path_join(char *out, size_t out_size, const char *a, const char *b) {
    size_t a_len;
    if (out == NULL || out_size == 0U) {
        return false;
    }
    if (a == NULL || b == NULL) {
        out[0] = '\0';
        return false;
    }
    a_len = strlen(a);
    if (a_len > 0U && a[a_len - 1U] == '/') {
        return kn_snprintf(out, out_size, "%s%s", a, b) >= 0;
    }
    return kn_snprintf(out, out_size, "%s/%s", a, b) >= 0;
}

const char *kn_home_dir(void) {
    const char *home = getenv("HOME");
    if (home != NULL && home[0] != '\0') {
        return home;
    }
    return ".";
}

bool kn_default_data_dir(char *out, size_t out_size) {
    const char *xdg = getenv("XDG_DATA_HOME");
    if (out == NULL || out_size == 0U) {
        return false;
    }
    if (xdg != NULL && xdg[0] != '\0') {
        return kn_snprintf(out, out_size, "%s/you-support-sotoa", xdg) >= 0;
    }
    return kn_snprintf(out, out_size, "%s/.local/share/you-support-sotoa", kn_home_dir()) >= 0;
}

bool kn_file_read_all(const char *path, char **out_data, size_t *out_len, KnError *err) {
    FILE *fp;
    long size;
    char *buf;
    size_t nread;
    if (out_data == NULL || path == NULL) {
        kn_error_set(err, "Invalid file read arguments");
        return false;
    }
    *out_data = NULL;
    if (out_len != NULL) {
        *out_len = 0U;
    }
    fp = fopen(path, "rb");
    if (fp == NULL) {
        kn_error_setf(err, "Unable to open file", path);
        return false;
    }
    if (fseek(fp, 0L, SEEK_END) != 0) {
        fclose(fp);
        kn_error_setf(err, "Unable to seek file", path);
        return false;
    }
    size = ftell(fp);
    if (size < 0L) {
        fclose(fp);
        kn_error_setf(err, "Unable to size file", path);
        return false;
    }
    if (fseek(fp, 0L, SEEK_SET) != 0) {
        fclose(fp);
        kn_error_setf(err, "Unable to rewind file", path);
        return false;
    }
    buf = (char *)malloc((size_t)size + 1U);
    if (buf == NULL) {
        fclose(fp);
        kn_error_set(err, "Out of memory reading file");
        return false;
    }
    nread = fread(buf, 1U, (size_t)size, fp);
    if (nread != (size_t)size) {
        free(buf);
        fclose(fp);
        kn_error_setf(err, "Unable to read file", path);
        return false;
    }
    buf[nread] = '\0';
    fclose(fp);
    *out_data = buf;
    if (out_len != NULL) {
        *out_len = nread;
    }
    kn_error_clear(err);
    return true;
}

bool kn_file_write_all(const char *path, const char *data, KnError *err) {
    FILE *fp;
    size_t len;
    if (path == NULL || data == NULL) {
        kn_error_set(err, "Invalid file write arguments");
        return false;
    }
    fp = fopen(path, "wb");
    if (fp == NULL) {
        kn_error_setf(err, "Unable to open file for writing", path);
        return false;
    }
    len = strlen(data);
    if (fwrite(data, 1U, len, fp) != len) {
        fclose(fp);
        kn_error_setf(err, "Unable to write file", path);
        return false;
    }
    if (fclose(fp) != 0) {
        kn_error_setf(err, "Unable to close file", path);
        return false;
    }
    kn_error_clear(err);
    return true;
}

bool kn_file_write_atomic(const char *path, const char *data, KnError *err) {
    char tmp[KN_MAX_PATH];
    int n;
    if (path == NULL || data == NULL) {
        kn_error_set(err, "Invalid atomic write arguments");
        return false;
    }
    n = kn_snprintf(tmp, sizeof(tmp), "%s.tmp.%ld", path, (long)getpid());
    if (n < 0) {
        kn_error_set(err, "File path is too long");
        return false;
    }
    if (!kn_file_write_all(tmp, data, err)) {
        remove(tmp);
        return false;
    }
    if (rename(tmp, path) != 0) {
        remove(tmp);
        kn_error_setf(err, "Unable to replace file", strerror(errno));
        return false;
    }
    kn_error_clear(err);
    return true;
}

static const char *kn_json_ws(const char *p) {
    while (p != NULL && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) {
        p++;
    }
    return p;
}

static int kn_hex_digit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static bool kn_parse_u4(const char *p, uint32_t *out) {
    uint32_t v = 0U;
    size_t i;
    for (i = 0U; i < 4U; i++) {
        if (p[i] == '\0') return false;
        int h = kn_hex_digit(p[i]);
        if (h < 0) return false;
        v = (v << 4U) | (uint32_t)h;
    }
    *out = v;
    return true;
}

static bool kn_emit_utf8(uint32_t cp, char *out, size_t out_size, size_t *io, KnError *err) {
    unsigned char bytes[4];
    size_t n = 0U;
    size_t k;
    size_t pos = (io != NULL) ? *io : 0U;
    if (cp == 0U) {
        kn_error_set(err, "JSON strings cannot contain NUL characters");
        return false;
    }
    if (cp <= 0x7FU) {
        bytes[n++] = (unsigned char)cp;
    } else if (cp <= 0x7FFU) {
        bytes[n++] = (unsigned char)(0xC0U | (cp >> 6U));
        bytes[n++] = (unsigned char)(0x80U | (cp & 0x3FU));
    } else if (cp <= 0xFFFFU) {
        bytes[n++] = (unsigned char)(0xE0U | (cp >> 12U));
        bytes[n++] = (unsigned char)(0x80U | ((cp >> 6U) & 0x3FU));
        bytes[n++] = (unsigned char)(0x80U | (cp & 0x3FU));
    } else {
        bytes[n++] = (unsigned char)(0xF0U | (cp >> 18U));
        bytes[n++] = (unsigned char)(0x80U | ((cp >> 12U) & 0x3FU));
        bytes[n++] = (unsigned char)(0x80U | ((cp >> 6U) & 0x3FU));
        bytes[n++] = (unsigned char)(0x80U | (cp & 0x3FU));
    }
    if (out != NULL) {
        if (out_size == 0U || pos + n >= out_size) {
            kn_error_set(err, "String is too long");
            return false;
        }
        for (k = 0U; k < n; k++) {
            out[pos++] = (char)bytes[k];
        }
        out[pos] = '\0';
    }
    if (io != NULL) {
        *io = pos + (out != NULL ? 0U : n);
    }
    return true;
}

bool kn_json_parse_string(const char **pp, char *out, size_t out_size, KnError *err) {
    const char *p;
    size_t pos = 0U;
    if (pp == NULL || *pp == NULL || (out != NULL && out_size == 0U)) {
        kn_error_set(err, "Invalid string arguments");
        return false;
    }
    if (out != NULL) {
        out[0] = '\0';
    }
    p = kn_json_ws(*pp);
    if (*p != '"') {
        kn_error_set(err, "Expected JSON string");
        return false;
    }
    p++;
    while (*p != '\0' && *p != '"') {
        unsigned char uc = (unsigned char)*p++;
        if (uc < 0x20U) {
            kn_error_set(err, "Unescaped control character in JSON string");
            return false;
        }
        if (uc == '\\') {
            char e = *p++;
            uint32_t cp = 0U;
            switch (e) {
            case '"': cp = '"'; break;
            case '\\': cp = '\\'; break;
            case '/': cp = '/'; break;
            case 'b': cp = '\b'; break;
            case 'f': cp = '\f'; break;
            case 'n': cp = '\n'; break;
            case 'r': cp = '\r'; break;
            case 't': cp = '\t'; break;
            case 'u': {
                uint32_t u;
                if (!kn_parse_u4(p, &u)) {
                    kn_error_set(err, "Invalid \\u escape in JSON string");
                    return false;
                }
                p += 4;
                if (u >= 0xD800U && u <= 0xDBFFU) {
                    uint32_t low;
                    if (p[0] != '\\' || p[1] != 'u' || !kn_parse_u4(p + 2, &low) || low < 0xDC00U || low > 0xDFFFU) {
                        kn_error_set(err, "Invalid surrogate pair in JSON string");
                        return false;
                    }
                    p += 6;
                    cp = 0x10000U + ((u - 0xD800U) << 10U) + (low - 0xDC00U);
                } else if (u >= 0xDC00U && u <= 0xDFFFU) {
                    kn_error_set(err, "Lone low surrogate in JSON string");
                    return false;
                } else {
                    cp = u;
                }
                break;
            }
            default:
                kn_error_set(err, "Invalid escape sequence in JSON string");
                return false;
            }
            if (!kn_emit_utf8(cp, out, out_size, &pos, err)) {
                return false;
            }
        } else {
            if (out != NULL) {
                if (pos + 1U >= out_size) {
                    kn_error_set(err, "String is too long");
                    return false;
                }
                out[pos] = (char)uc;
                pos++;
                out[pos] = '\0';
            } else {
                pos++;
            }
        }
    }
    if (*p != '"') {
        kn_error_set(err, "Unterminated JSON string");
        return false;
    }
    *pp = p + 1;
    return true;
}

static bool kn_json_parse_value(const char **pp, int depth, KnError *err) {
    const char *p;
    if (depth > KN_JSON_MAX_DEPTH) {
        kn_error_set(err, "JSON nesting is too deep");
        return false;
    }
    p = kn_json_ws(*pp);
    if (*p == '"') {
        if (!kn_json_parse_string(&p, NULL, 0U, err)) {
            return false;
        }
        *pp = p;
        return true;
    }
    if (*p == '{') {
        p = kn_json_ws(p + 1);
        if (*p == '}') {
            *pp = p + 1;
            return true;
        }
        for (;;) {
            if (!kn_json_parse_string(&p, NULL, 0U, err)) {
                return false;
            }
            p = kn_json_ws(p);
            if (*p != ':') {
                kn_error_set(err, "Expected ':' after JSON object key");
                return false;
            }
            p++;
            if (!kn_json_parse_value(&p, depth + 1, err)) {
                return false;
            }
            p = kn_json_ws(p);
            if (*p == ',') {
                p = kn_json_ws(p + 1);
                continue;
            }
            if (*p == '}') {
                *pp = p + 1;
                return true;
            }
            kn_error_set(err, "Expected ',' or '}' in JSON object");
            return false;
        }
    }
    if (*p == '[') {
        p = kn_json_ws(p + 1);
        if (*p == ']') {
            *pp = p + 1;
            return true;
        }
        for (;;) {
            if (!kn_json_parse_value(&p, depth + 1, err)) {
                return false;
            }
            p = kn_json_ws(p);
            if (*p == ',') {
                p = kn_json_ws(p + 1);
                continue;
            }
            if (*p == ']') {
                *pp = p + 1;
                return true;
            }
            kn_error_set(err, "Expected ',' or ']' in JSON array");
            return false;
        }
    }
    if (strncmp(p, "true", 4) == 0) {
        *pp = p + 4;
        return true;
    }
    if (strncmp(p, "false", 5) == 0) {
        *pp = p + 5;
        return true;
    }
    if (strncmp(p, "null", 4) == 0) {
        *pp = p + 4;
        return true;
    }
    if (*p == '-' || (*p >= '0' && *p <= '9')) {
        if (*p == '-') {
            p++;
        }
        if (*p == '0') {
            p++;
        } else if (*p >= '1' && *p <= '9') {
            while (*p >= '0' && *p <= '9') p++;
        } else {
            kn_error_set(err, "Invalid number in JSON");
            return false;
        }
        if (*p == '.') {
            p++;
            if (!(*p >= '0' && *p <= '9')) {
                kn_error_set(err, "Invalid number fraction in JSON");
                return false;
            }
            while (*p >= '0' && *p <= '9') p++;
        }
        if (*p == 'e' || *p == 'E') {
            p++;
            if (*p == '+' || *p == '-') p++;
            if (!(*p >= '0' && *p <= '9')) {
                kn_error_set(err, "Invalid number exponent in JSON");
                return false;
            }
            while (*p >= '0' && *p <= '9') p++;
        }
        *pp = p;
        return true;
    }
    kn_error_set(err, "Unexpected character in JSON");
    return false;
}

bool kn_json_skip_value(const char **pp, KnError *err) {
    if (pp == NULL || *pp == NULL) {
        kn_error_set(err, "Invalid JSON value pointer");
        return false;
    }
    return kn_json_parse_value(pp, 0, err);
}

bool kn_json_validate(const char *text, KnError *err) {
    const char *p = text;
    if (text == NULL) {
        kn_error_set(err, "JSON text is NULL");
        return false;
    }
    if (!kn_json_parse_value(&p, 1, err)) {
        return false;
    }
    p = kn_json_ws(p);
    if (*p != '\0') {
        kn_error_set(err, "Trailing characters after JSON value");
        return false;
    }
    kn_error_clear(err);
    return true;
}

char *kn_utc_now(char *buf, size_t buf_size) {
    time_t now = time(NULL);
    struct tm tmv;
    if (buf == NULL || buf_size == 0U) {
        return NULL;
    }
#if defined(_POSIX_THREAD_SAFE_FUNCTIONS)
    if (gmtime_r(&now, &tmv) == NULL) {
        (void)kn_snprintf(buf, buf_size, "1970-01-01T00:00:00+00:00");
        return buf;
    }
#else
    {
        struct tm *tmp = gmtime(&now);
        if (tmp == NULL) {
            (void)kn_snprintf(buf, buf_size, "1970-01-01T00:00:00+00:00");
            return buf;
        }
        tmv = *tmp;
    }
#endif
    if (kn_snprintf(buf, buf_size, "%04d-%02d-%02dT%02d:%02d:%02d+00:00",
                    tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday,
                    tmv.tm_hour, tmv.tm_min, tmv.tm_sec) < 0) {
        (void)kn_snprintf(buf, buf_size, "1970-01-01T00:00:00+00:00");
    }
    return buf;
}

int64_t kn_utc_now_epoch(void) {
    return (int64_t)time(NULL);
}

char *kn_uuid4(char *buf, size_t buf_size) {
    unsigned char b[16];
    FILE *fp;
    size_t n = 0U;
    if (buf == NULL || buf_size < 37U) {
        return NULL;
    }
    buf[0] = '\0';
    fp = fopen("/dev/urandom", "rb");
    if (fp != NULL) {
        n = fread(b, 1U, sizeof(b), fp);
        fclose(fp);
    }
    if (n != sizeof(b)) {
        static unsigned long counter = 0UL;
        struct timespec ts;
        unsigned int seed;
        size_t i;
        counter++;
        (void)timespec_get(&ts, TIME_UTC);
        seed = (unsigned int)ts.tv_nsec ^ (unsigned int)ts.tv_sec ^ (unsigned int)getpid() ^ (unsigned int)(counter * 2654435761UL);
        for (i = 0U; i < sizeof(b); i++) {
            seed = seed * 1664525U + 1013904223U + (unsigned int)i;
            b[i] = (unsigned char)((seed >> 16) & 0xFFU);
        }
    }
    b[6] = (unsigned char)((b[6] & 0x0FU) | 0x40U);
    b[8] = (unsigned char)((b[8] & 0x3FU) | 0x80U);
    (void)kn_snprintf(buf, buf_size,
                      "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
                      b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7], b[8], b[9], b[10], b[11], b[12],
                      b[13], b[14], b[15]);
    return buf;
}
