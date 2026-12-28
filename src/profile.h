#ifndef KIDNET_PROFILE_H
#define KIDNET_PROFILE_H

#include <stdbool.h>
#include <stddef.h>
#include <sqlite3.h>

#include "db.h"
#include "util.h"

#define KN_GRADE_COUNT 9

typedef struct {
    char id[KN_MAX_ID];
    char name[KN_MAX_NAME];
    char grade_band[64];
    char preferences_json[1024];
    char created_at[32];
    char updated_at[32];
} KnProfile;

typedef struct {
    KnProfile items[64];
    size_t count;
} KnProfileList;

const char *const *kn_grade_bands(void);
bool kn_grade_band_valid(const char *grade_band);

bool kn_profile_create(KnDb *db, const char *name, const char *grade_band, const char *preferences_json,
                       KnProfile *out, KnError *err);
bool kn_profile_get(KnDb *db, const char *id, KnProfile *out, KnError *err);
bool kn_profile_list(KnDb *db, KnProfileList *out, KnError *err);
bool kn_profile_update(KnDb *db, const char *id, const char *name, const char *grade_band,
                       const char *preferences_json, KnProfile *out, KnError *err);
bool kn_profile_delete(KnDb *db, const char *id, KnError *err);

#endif
