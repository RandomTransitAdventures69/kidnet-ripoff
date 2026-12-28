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
    if (n < 0) {
        dst[0] = '\0';
        return -1;
    }
    if ((size_t)n >= dst_size) {
        dst[dst_size - 1U] = '\0';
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

static bool kn_is_dir(const char *path) {
    struct stat st;
    if (stat(path, &st) != 0) {
        return false;
    }
    return S_ISDIR(st.st_mode);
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
    if (tmp[len - 1U] == '/') {
        tmp[len - 1U] = '\0';
    }
    for (i = 1U; tmp[i] != '\0'; i++) {
        if (tmp[i] == '/') {
            char saved = tmp[i];
            tmp[i] = '\0';
            if (!kn_is_dir(tmp)) {
                if (mkdir(tmp, 0700) != 0 && errno != EEXIST) {
                    return false;
                }
            }
            tmp[i] = saved;
        }
    }
    if (!kn_is_dir(tmp)) {
        if (mkdir(tmp, 0700) != 0 && errno != EEXIST) {
            return false;
        }
    }
    return kn_is_dir(tmp);
}

bool kn_path_join(char *out, size_t out_size, const char *a, const char *b) {
    size_t a_len;
    if (out == NULL || out_size == 0U || a == NULL || b == NULL) {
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
    if (xdg != NULL && xdg[0] != '\0') {
        return kn_snprintf(out, out_size, "%s/kidnet", xdg) >= 0;
    }
    return kn_snprintf(out, out_size, "%s/.local/share/kidnet", kn_home_dir()) >= 0;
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

char *kn_utc_now(char *buf, size_t buf_size) {
    time_t now = time(NULL);
    struct tm tmv;
    if (buf == NULL || buf_size == 0U) {
        return NULL;
    }
#if defined(_POSIX_THREAD_SAFE_FUNCTIONS)
    if (gmtime_r(&now, &tmv) == NULL) {
        (void)kn_snprintf(buf, buf_size, "1970-01-01T00:00:00Z");
        return buf;
    }
#else
    struct tm *tmp = gmtime(&now);
    if (tmp == NULL) {
        (void)kn_snprintf(buf, buf_size, "1970-01-01T00:00:00Z");
        return buf;
    }
    tmv = *tmp;
#endif
    if (strftime(buf, buf_size, "%Y-%m-%dT%H:%M:%SZ", &tmv) == 0U) {
        (void)kn_snprintf(buf, buf_size, "1970-01-01T00:00:00Z");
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
    fp = fopen("/dev/urandom", "rb");
    if (fp != NULL) {
        n = fread(b, 1U, sizeof(b), fp);
        fclose(fp);
    }
    if (n != sizeof(b)) {
        /* Fallback: not cryptographic, but sufficient for local IDs. */
        unsigned int seed = (unsigned int)time(NULL) ^ (unsigned int)getpid();
        size_t i;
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
