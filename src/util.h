#ifndef KIDNET_UTIL_H
#define KIDNET_UTIL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define KN_MAX_NAME 128
#define KN_MAX_ID 64
#define KN_MAX_PATH 1024
#define KN_MAX_TEXT 512
#define KN_MAX_ANSWERS 8
#define KN_MAX_QUESTIONS 32
#define KN_MAX_LESSONS 32
#define KN_MAX_TEMPLATES 32

typedef struct {
    bool ok;
    char message[256];
} KnError;

void kn_error_set(KnError *err, const char *msg);
void kn_error_clear(KnError *err);
void kn_error_setf(KnError *err, const char *prefix, const char *detail);

char *kn_strdup(const char *s);
char *kn_strndup(const char *s, size_t n);
int kn_snprintf(char *dst, size_t dst_size, const char *fmt, ...);
bool kn_streq(const char *a, const char *b);
void kn_trim(char *s);

bool kn_mkdir_p(const char *path);
bool kn_path_join(char *out, size_t out_size, const char *a, const char *b);
const char *kn_home_dir(void);
bool kn_default_data_dir(char *out, size_t out_size);
bool kn_file_read_all(const char *path, char **out_data, size_t *out_len, KnError *err);
bool kn_file_write_all(const char *path, const char *data, KnError *err);

char *kn_utc_now(char *buf, size_t buf_size);
int64_t kn_utc_now_epoch(void);
char *kn_uuid4(char *buf, size_t buf_size);

#endif
