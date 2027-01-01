#ifndef KIDNET_UTIL_H
#define KIDNET_UTIL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define KN_MAX_NAME 128
#define KN_MAX_ID 64
#define KN_MAX_PATH 1024
#define KN_MAX_TEXT 1024
#define KN_MAX_ANSWERS 12
#define KN_MAX_QUESTIONS 64
#define KN_MAX_LESSONS 64
#define KN_MAX_TEMPLATES 256

typedef struct {
    bool ok;
    char message[256];
} KnError;

void kn_error_set(KnError *err, const char *msg);
void kn_error_clear(KnError *err);
void kn_error_setf(KnError *err, const char *prefix, const char *detail);

char *kn_strdup(const char *s);
char *kn_strndup(const char *s, size_t n);
/* Returns number of bytes written (excluding NUL) on success, or -1 on error/truncation.
 * dst is always NUL-terminated when dst != NULL and dst_size > 0. */
int kn_snprintf(char *dst, size_t dst_size, const char *fmt, ...);
bool kn_streq(const char *a, const char *b);
void kn_trim(char *s);

bool kn_path_is_dir(const char *path);
bool kn_path_is_file(const char *path);
bool kn_mkdir_p(const char *path);
bool kn_path_join(char *out, size_t out_size, const char *a, const char *b);
const char *kn_home_dir(void);
bool kn_default_data_dir(char *out, size_t out_size);
bool kn_file_read_all(const char *path, char **out_data, size_t *out_len, KnError *err);
bool kn_file_write_all(const char *path, const char *data, KnError *err);
bool kn_file_write_atomic(const char *path, const char *data, KnError *err);

/* Strict RFC 8259 JSON helpers. Strings decode \uXXXX escapes (including surrogate
 * pairs) to UTF-8; U+0000 and unescaped control characters are rejected. When
 * out == NULL the string is validated and skipped without length limits. */
bool kn_json_parse_string(const char **pp, char *out, size_t out_size, KnError *err);
bool kn_json_validate(const char *text, KnError *err);
/* Validate and advance *pp past one complete RFC 8259 JSON value. */
bool kn_json_skip_value(const char **pp, KnError *err);

char *kn_utc_now(char *buf, size_t buf_size);
int64_t kn_utc_now_epoch(void);
char *kn_uuid4(char *buf, size_t buf_size);

#endif
