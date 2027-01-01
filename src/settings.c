#include "settings.h"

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

static const char *kn_json_ws(const char *p) {
    while (p != NULL && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) {
        p++;
    }
    return p;
}

static bool kn_skip_json_value(const char **pp) {
    return kn_json_skip_value(pp, NULL);
}

static bool kn_find_setting_value(const char *json, const char *key, const char **out_val) {
    const char *p = kn_json_ws(json);
    if (*p != '{') {
        return false;
    }
    p = kn_json_ws(p + 1);
    while (*p != '\0' && *p != '}') {
        char k[128];
        const char *val;
        if (!kn_json_parse_string(&p, k, sizeof(k), NULL)) {
            return false;
        }
        p = kn_json_ws(p);
        if (*p != ':') {
            return false;
        }
        val = kn_json_ws(p + 1);
        if (strcmp(k, key) == 0) {
            *out_val = val;
            return true;
        }
        p = val;
        if (!kn_skip_json_value(&p)) {
            return false;
        }
        p = kn_json_ws(p);
        if (*p == ',') {
            p = kn_json_ws(p + 1);
        } else {
            break;
        }
    }
    return false;
}

static bool kn_json_extract_bool(const char *json, const char *key, bool *out_value) {
    const char *p = NULL;
    if (!kn_find_setting_value(json, key, &p)) {
        return false;
    }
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

static bool kn_json_extract_string(const char *json, const char *key, char *out, size_t out_size) {
    const char *p = NULL;
    if (!kn_find_setting_value(json, key, &p)) {
        return false;
    }
    return kn_json_parse_string(&p, out, out_size, NULL);
}

static bool kn_json_append_char(char *out, size_t out_size, size_t *pos, char c) {
    if (*pos + 1U >= out_size) {
        return false;
    }
    out[*pos] = c;
    (*pos)++;
    out[*pos] = '\0';
    return true;
}

static bool kn_json_append_escaped(char *out, size_t out_size, size_t *pos, const char *s) {
    size_t i = 0U;
    if (!kn_json_append_char(out, out_size, pos, '"')) {
        return false;
    }
    while (s[i] != '\0') {
        unsigned char c = (unsigned char)s[i++];
        if (c == '"' || c == '\\') {
            if (!kn_json_append_char(out, out_size, pos, '\\') || !kn_json_append_char(out, out_size, pos, (char)c)) {
                return false;
            }
        } else if (c == '\b' || c == '\f' || c == '\n' || c == '\r' || c == '\t') {
            char esc = c == '\b' ? 'b' : (c == '\f' ? 'f' : (c == '\n' ? 'n' : (c == '\r' ? 'r' : 't')));
            if (!kn_json_append_char(out, out_size, pos, '\\') || !kn_json_append_char(out, out_size, pos, esc)) {
                return false;
            }
        } else if (c < 0x20U) {
            char ubuf[8];
            (void)snprintf(ubuf, sizeof(ubuf), "\\u%04x", (unsigned int)c);
            for (size_t k = 0U; ubuf[k] != '\0'; k++) {
                if (!kn_json_append_char(out, out_size, pos, ubuf[k])) {
                    return false;
                }
            }
        } else if (!kn_json_append_char(out, out_size, pos, (char)c)) {
            return false;
        }
    }
    return kn_json_append_char(out, out_size, pos, '"');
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
        if (!kn_path_is_file(path)) {
            kn_error_clear(err);
            return true;
        }
        return false;
    }
    if (!kn_json_validate(data, err) || kn_json_ws(data)[0] != '{') {
        free(data);
        kn_error_setf(err, "Settings file must contain a JSON object", path);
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

static bool kn_append_raw(char *out, size_t out_size, size_t *pos, const char *data, size_t len) {
    if (*pos >= out_size || len >= out_size - *pos) {
        return false;
    }
    memcpy(out + *pos, data, len);
    *pos += len;
    out[*pos] = '\0';
    return true;
}

static bool kn_is_known_key(const char *key) {
    return strcmp(key, "audio_enabled") == 0 ||
           strcmp(key, "large_text") == 0 ||
           strcmp(key, "reduce_motion") == 0 ||
           strcmp(key, "music_file") == 0 ||
           strcmp(key, "active_profile_id") == 0;
}

bool kn_settings_save(const char *path, const KnSettings *settings, KnError *err) {
    char json[32768];
    size_t pos = 0U;
    char dir[KN_MAX_PATH];
    const char *slash;
    int n;
    if (path == NULL || settings == NULL) {
        kn_error_set(err, "Invalid settings save arguments");
        return false;
    }
    json[0] = '\0';
    n = snprintf(json, sizeof(json),
                 "{\n"
                 "  \"audio_enabled\": %s,\n"
                 "  \"large_text\": %s,\n"
                 "  \"reduce_motion\": %s,\n"
                 "  \"music_file\": ",
                 settings->audio_enabled ? "true" : "false",
                 settings->large_text ? "true" : "false",
                 settings->reduce_motion ? "true" : "false");
    if (n < 0 || (size_t)n >= sizeof(json)) {
        kn_error_set(err, "Unable to serialize settings");
        return false;
    }
    pos = (size_t)n;
    if (!kn_json_append_escaped(json, sizeof(json), &pos, settings->music_file) ||
        !kn_append_raw(json, sizeof(json), &pos, ",\n  \"active_profile_id\": ", strlen(",\n  \"active_profile_id\": "))) {
        kn_error_set(err, "Settings JSON is too large");
        return false;
    }
    if (settings->active_profile_id[0] == '\0') {
        if (!kn_append_raw(json, sizeof(json), &pos, "null", strlen("null"))) {
            kn_error_set(err, "Settings JSON is too large");
            return false;
        }
    } else if (!kn_json_append_escaped(json, sizeof(json), &pos, settings->active_profile_id)) {
        kn_error_set(err, "Settings JSON is too large");
        return false;
    }

    /* Preserve any unknown top-level keys already stored in settings.json. */
    if (kn_path_is_file(path)) {
        char *existing = NULL;
        if (kn_file_read_all(path, &existing, NULL, NULL)) {
            if (kn_json_validate(existing, NULL)) {
                const char *p = kn_json_ws(existing);
                if (*p == '{') {
                    p = kn_json_ws(p + 1);
                    while (*p != '\0' && *p != '}') {
                        char key[128];
                        const char *key_start = p;
                        const char *val_start;
                        const char *val_end;
                        if (!kn_json_parse_string(&p, key, sizeof(key), NULL)) break;
                        p = kn_json_ws(p);
                        if (*p != ':') break;
                        val_start = kn_json_ws(p + 1);
                        val_end = val_start;
                        if (!kn_skip_json_value(&val_end)) break;
                        if (!kn_is_known_key(key)) {
                            if (!kn_append_raw(json, sizeof(json), &pos, ",\n  ", strlen(",\n  ")) ||
                                !kn_append_raw(json, sizeof(json), &pos, key_start, (size_t)(val_start - key_start)) ||
                                !kn_append_raw(json, sizeof(json), &pos, val_start, (size_t)(val_end - val_start))) {
                                free(existing);
                                kn_error_set(err, "Settings JSON is too large");
                                return false;
                            }
                        }
                        p = kn_json_ws(val_end);
                        if (*p == ',') {
                            p = kn_json_ws(p + 1);
                        } else {
                            break;
                        }
                    }
                }
            }
            free(existing);
        }
    }

    n = snprintf(json + pos, sizeof(json) - pos, "\n}\n");
    if (n < 0 || (size_t)n >= sizeof(json) - pos) {
        kn_error_set(err, "Settings JSON is too large");
        return false;
    }

    slash = strrchr(path, '/');
    if (slash != NULL) {
        size_t len = (size_t)(slash - path);
        if (len >= sizeof(dir)) {
            kn_error_set(err, "Settings path is too long");
            return false;
        }
        memcpy(dir, path, len);
        dir[len] = '\0';
        if (dir[0] != '\0' && !kn_mkdir_p(dir)) {
            kn_error_set(err, "Unable to create settings directory");
            return false;
        }
    }
    return kn_file_write_atomic(path, json, err);
}

bool kn_settings_profile_get_bool(KnDb *db, const char *profile_id, const char *key, bool fallback, bool *out_value, KnError *err) {
    sqlite3_stmt *stmt = NULL;
    int rc;
    if (db == NULL || db->handle == NULL || profile_id == NULL || key == NULL || key[0] == '\0' || out_value == NULL) {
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
    if (db == NULL || db->handle == NULL || profile_id == NULL || key == NULL || key[0] == '\0') {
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
