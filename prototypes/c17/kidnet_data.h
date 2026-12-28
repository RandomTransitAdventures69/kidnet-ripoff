#ifndef KIDNET_DATA_H
#define KIDNET_DATA_H

#include <stdbool.h>
#include <stddef.h>
#include <sqlite3.h>

#define KN_MAX_LESSONS 512
#define KN_MAX_PROFILES 128
#define KN_MAX_QUESTIONS 32
#define KN_MAX_ANSWERS 16

typedef struct {
    char id[64];
    char name[128];
    char grade_band[32];
} KnProfile;

typedef struct {
    char id[96];
    char template_id[64];
    char title[192];
    char subject[64];
    char grade_band[32];
    char difficulty[16];
    size_t question_count;
} KnLesson;

typedef struct {
    char id[64];
    char prompt[512];
    char answers[KN_MAX_ANSWERS][192];
    size_t answer_count;
    char correct_answer[192];
    char explanation[512];
} KnQuestion;

typedef struct {
    KnQuestion questions[KN_MAX_QUESTIONS];
    size_t question_count;
} KnLessonContent;

typedef struct {
    char profile_id[64];
    char event_type[32];
    unsigned duration_seconds;
    char occurred_at[32];
} KnActivityEvent;

typedef struct {
    bool enabled;
    bool has_daily_limit;
    unsigned daily_limit_minutes;
    unsigned used_today_seconds;
} KnScreenTimePolicy;

typedef struct {
    sqlite3 *database;
    char data_dir[1024];
    char database_path[1200];
    char settings_path[1200];
    char content_dir[1024];
    char error[512];
    KnLesson lessons[KN_MAX_LESSONS];
    size_t lesson_count;
} KnApp;

bool kn_app_open(KnApp *app, const char *data_dir, const char *content_dir);
void kn_app_close(KnApp *app);
bool kn_load_catalog(KnApp *app);
bool kn_load_lesson(KnApp *app, const KnLesson *lesson, KnLessonContent *content);

bool kn_list_profiles(KnApp *app, KnProfile *profiles, size_t capacity, size_t *count);
bool kn_create_profile(KnApp *app, const char *name, const char *grade_band,
                       KnProfile *created);
bool kn_update_profile(KnApp *app, const KnProfile *profile);
bool kn_delete_profile(KnApp *app, const char *profile_id);
bool kn_get_active_profile(KnApp *app, char profile_id[64]);
bool kn_set_active_profile(KnApp *app, const char *profile_id);

bool kn_completed_lessons(KnApp *app, const char *profile_id,
                          char ids[KN_MAX_LESSONS][96], size_t *count);
bool kn_record_attempt(KnApp *app, const char *profile_id, const char *lesson_id,
                       unsigned score, unsigned max_score);
bool kn_attempt_summary(KnApp *app, const char *profile_id, const char *lesson_id,
                        unsigned *attempt_count, unsigned *best_score,
                        unsigned *best_max_score);

bool kn_get_policy(KnApp *app, const char *profile_id, KnScreenTimePolicy *policy);
bool kn_set_policy(KnApp *app, const char *profile_id,
                   const KnScreenTimePolicy *policy);
bool kn_record_activity(KnApp *app, const char *profile_id, const char *event_type,
                        unsigned duration_seconds);
bool kn_list_activity(KnApp *app, const char *profile_id, KnActivityEvent *events,
                      size_t capacity, size_t *count);

bool kn_get_system_setting(KnApp *app, const char *key, char *value, size_t size);
bool kn_set_system_setting(KnApp *app, const char *key, const char *json_value);
bool kn_get_profile_setting(KnApp *app, const char *profile_id, const char *key,
                            char *json_value, size_t size);
bool kn_set_profile_setting(KnApp *app, const char *profile_id, const char *key,
                            const char *json_value);

#endif
