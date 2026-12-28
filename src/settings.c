#include "settings.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "profile.h"

void kn_settings_default(KnSettings *settings) {
    if (settings == NULL) {
        return;
    }
    settings->audio_enabled = false;
    settings->large_text = false;
    settings->reduce_motion = false;
    settings->music_file[0] = '\0';
    settings->active_profile_id[0] = '\0';
}

static const char *kn_json_skip_ws(const char *p) {
    while (p != NULL && *p != '\0' && isspace((unsigned char)*p)) {
        p++;
    }
    return p;
}

static bool kn_json_extract_string(const char *json, const char *key, char *out, size_t out_size) {
    char needle[128];
    const char *p;
    size_t i = 0U;
    if (json == NULL || key == NULL || out == NULL || out_size == 0U) {
        return false;
    }
    (void)kn_snprintf(needle, sizeof(needle), "\"%s\"", key);
    p = strstr(json, needle);
    if (p == NULL) {
        return false;
    }
    p += strlen(needle);
    p = kn_json_skip_ws(p);
    if (p == NULL || *p != ':') {
        return false;
    }
    p++;
    p = kn_json_skip_ws(p);
    if (p == NULL || *p != '"') {
        return false;
    }
    p++;
    while (*p != '\0' && *p != '"') {
        char c = *p++;
        if (c == '\\') {
            char e = *p++;
            switch (e) {
            case '"': c = '"'; break;
            case '\\': c = '\\'; break;
            case 'n': c = '\n'; break;
            case 't': c = '\t'; break;
            case 'r': c = '\r'; break;
            default: c = e; break;
            }
        }
        if (i + 1U < out_size) {
            out[i++] = c;
        }
    }
    out[i] = '\0';
    return *p == '"';
}

static bool kn_json_extract_bool(const char *json, const char *key, bool *out_value) {
    char needle[128];
    const char *p;
    if (json == NULL || key == NULL || out_value == NULL) {
        return false;
    }
    (void)kn_snprintf(needle, sizeof(needle), "\"%s\"", key);
    p = strstr(json, needle);
    if (p == NULL) {
        return false;
    }
    p += strlen(needle);
    p = kn_json_skip_ws(p);
    if (p == NULL || *p != ':') {
        return false;
    }
    p++;
    p = kn_json_skip_ws(p);
    if (strncmp(p, "true", 4) == 0) {
        *out_value = true;
        return true;
    }
    if (strncmp(p, "false", 5) == 0) {
        *out_value = false;
        return true;
    }
    return false;
}

static void kn_json_append_escaped(char *out, size_t out_size, const char *s) {
    size_t len = strlen(out);
    size_t i = 0U;
    while (s[i] != '\0' && len + 2U < out_size) {
        char c = s[i++];
        if (c == '"' || c == '\\') {
            if (len + 2U >= out_size) {
                break;
            }
            out[len++] = '\\';
            out[len++] = c;
        } else if (c == '\n') {
            if (len + 2U >= out_size) {
                break;
            }
            out[len++] = '\\';
            out[len++] = 'n';
        } else if ((unsigned char)c >= 0x20U) {
            out[len++] = c;
        }
    }
    out[len] = '\0';
}

bool kn_settings_load(const char *path, KnSettings *settings, KnError *err) {
    char *data = NULL;
    bool b = false;
    char s[KN_MAX_PATH];
    if (settings == NULL || path == NULL) {
        kn_error_set(err, "Invalid settings arguments");
        return false;
    }
    kn_settings_default(settings);
    if (!kn_file_read_all(path, &data, NULL, err)) {
        /* Missing settings file is not fatal. */
        if (strstr(err->message, "Unable to open file") != NULL) {
            kn_error_clear(err);
            return true;
        }
        return false;
    }
    if (kn_json_extract_bool(data, "audio_enabled", &b)) {
        settings->audio_enabled = b;
    }
    if (kn_json_extract_bool(data, "large_text", &b)) {
        settings->large_text = b;
    }
    if (kn_json_extract_bool(data, "reduce_motion", &b)) {
        settings->reduce_motion = b;
    }
    if (kn_json_extract_string(data, "music_file", s, sizeof(s))) {
        (void)kn_snprintf(settings->music_file, sizeof(settings->music_file), "%s", s);
    }
    if (kn_json_extract_string(data, "active_profile_id", s, sizeof(s))) {
        (void)kn_snprintf(settings->active_profile_id, sizeof(settings->active_profile_id), "%s", s);
    }
    free(data);
    kn_error_clear(err);
    return true;
}

bool kn_settings_save(const char *path, const KnSettings *settings, KnError *err) {
    char json[2048];
    char dir[KN_MAX_PATH];
    const char *slash;
    if (path == NULL || settings == NULL) {
        kn_error_set(err, "Invalid settings save arguments");
        return false;
    }
    (void)kn_snprintf(json, sizeof(json),
                      "{\n"
                      "  \"audio_enabled\": %s,\n"
                      "  \"large_text\": %s,\n"
                      "  \"reduce_motion\": %s,\n"
                      "  \"music_file\": \"",
                      settings->audio_enabled ? "true" : "false",
                      settings->large_text ? "true" : "false",
                      settings->reduce_motion ? "true" : "false");
    kn_json_append_escaped(json, sizeof(json), settings->music_file);
    (void)strncat(json, "\",\n  \"active_profile_id\": \"", sizeof(json) - strlen(json) - 1U);
    kn_json_append_escaped(json, sizeof(json), settings->active_profile_id);
    (void)strncat(json, "\"\n}\n", sizeof(json) - strlen(json) - 1U);

    slash = strrchr(path, '/');
    if (slash != NULL) {
        size_t len = (size_t)(slash - path);
        if (len >= sizeof(dir)) {
            kn_error_set(err, "Settings path is too long");
            return false;
        }
        memcpy(dir, path, len);
        dir[len] = '\0';
        if (!kn_mkdir_p(dir)) {
            kn_error_set(err, "Unable to create settings directory");
            return false;
        }
    }
    return kn_file_write_all(path, json, err);
}

bool kn_settings_profile_get_bool(KnDb *db, const char *profile_id, const char *key, bool fallback, bool *out_value, KnError *err) {
    sqlite3_stmt *stmt = NULL;
    int rc;
    if (db == NULL || db->handle == NULL || profile_id == NULL || key == NULL || out_value == NULL) {
        kn_error_set(err, "Invalid profile setting request");
        return false;
    }
    *out_value = fallback;
    rc = sqlite3_prepare_v2(db->handle,
                            "SELECT value_json FROM profile_settings WHERE profile_id=? AND key=?",
                            -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        kn_error_setf(err, "Database error", sqlite3_errmsg(db->handle));
        return false;
    }
    sqlite3_bind_text(stmt, 1, profile_id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, key, -1, SQLITE_TRANSIENT);
    rc = sqlite3_step(stmt);
    if (rc == SQLITE_ROW) {
        const unsigned char *val = sqlite3_column_text(stmt, 0);
        if (val != NULL && strcmp((const char *)val, "true") == 0) {
            *out_value = true;
        } else if (val != NULL && strcmp((const char *)val, "false") == 0) {
            *out_value = false;
        }
        sqlite3_finalize(stmt);
        kn_error_clear(err);
        return true;
    }
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
        kn_error_setf(err, "Unable to read profile setting", sqlite3_errmsg(db->handle));
        return false;
    }
    /* Ensure profile exists to match behavior. */
    {
        KnProfile p;
        if (!kn_profile_get(db, profile_id, &p, err)) {
            return false;
        }
    }
    kn_error_clear(err);
    return true;
}

bool kn_settings_profile_set_bool(KnDb *db, const char *profile_id, const char *key, bool value, KnError *err) {
    sqlite3_stmt *stmt = NULL;
    int rc;
    KnProfile p;
    if (db == NULL || db->handle == NULL || profile_id == NULL || key == NULL) {
        kn_error_set(err, "Invalid profile setting request");
        return false;
    }
    if (!kn_profile_get(db, profile_id, &p, err)) {
        return false;
    }
    rc = sqlite3_prepare_v2(db->handle,
                            "INSERT INTO profile_settings(profile_id,key,value_json) VALUES (?,?,?) "
                            "ON CONFLICT(profile_id,key) DO UPDATE SET value_json=excluded.value_json",
                            -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        kn_error_setf(err, "Database error", sqlite3_errmsg(db->handle));
        return false;
    }
    sqlite3_bind_text(stmt, 1, profile_id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, key, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, value ? "true" : "false", -1, SQLITE_TRANSIENT);
    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
        kn_error_setf(err, "Unable to save profile setting", sqlite3_errmsg(db->handle));
        return false;
    }
    kn_error_clear(err);
    return true;
}
