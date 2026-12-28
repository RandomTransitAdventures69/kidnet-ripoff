#ifndef KIDNET_SETTINGS_H
#define KIDNET_SETTINGS_H

#include <stdbool.h>

#include "db.h"
#include "util.h"

typedef struct {
    bool audio_enabled;
    bool large_text;
    bool reduce_motion;
    char music_file[KN_MAX_PATH];
    char active_profile_id[KN_MAX_ID];
} KnSettings;

void kn_settings_default(KnSettings *settings);
bool kn_settings_load(const char *path, KnSettings *settings, KnError *err);
bool kn_settings_save(const char *path, const KnSettings *settings, KnError *err);

bool kn_settings_profile_get_bool(KnDb *db, const char *profile_id, const char *key, bool fallback, bool *out_value, KnError *err);
bool kn_settings_profile_set_bool(KnDb *db, const char *profile_id, const char *key, bool value, KnError *err);

#endif
