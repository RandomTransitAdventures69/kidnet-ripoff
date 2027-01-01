#include "profile.h"

#include <stdio.h>
#include <string.h>

static const char *KN_GRADE_BANDS[KN_GRADE_COUNT] = {
    "VPK", "Pre-K", "Kindergarten", "Grade 1", "Grade 2", "Grade 3", "Grade 4", "Grade 5", "Grades 6-8"
};

const char *const *kn_grade_bands(void) {
    return KN_GRADE_BANDS;
}

bool kn_grade_band_valid(const char *grade_band) {
    size_t i;
    if (grade_band == NULL) {
        return false;
    }
    for (i = 0U; i < KN_GRADE_COUNT; i++) {
        if (kn_streq(grade_band, KN_GRADE_BANDS[i])) {
            return true;
        }
    }
    return false;
}

static bool kn_validate_prefs(const char *prefs, KnError *err) {
    const char *p = prefs;
    if (strlen(prefs) >= 1024U) {
        kn_error_set(err, "Profile preferences JSON is too large");
        return false;
    }
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    if (*p != '{') {
        kn_error_set(err, "Profile preferences must be a JSON object");
        return false;
    }
    if (!kn_json_validate(prefs, err)) {
        return false;
    }
    return true;
}

static bool kn_profile_from_stmt(sqlite3_stmt *stmt, KnProfile *out) {
    const unsigned char *id = sqlite3_column_text(stmt, 0);
    const unsigned char *name = sqlite3_column_text(stmt, 1);
    const unsigned char *grade = sqlite3_column_text(stmt, 2);
    const unsigned char *prefs = sqlite3_column_text(stmt, 3);
    const unsigned char *created = sqlite3_column_text(stmt, 4);
    const unsigned char *updated = sqlite3_column_text(stmt, 5);
    if (out == NULL || id == NULL || name == NULL || grade == NULL || prefs == NULL || created == NULL || updated == NULL) {
        return false;
    }
    (void)kn_snprintf(out->id, sizeof(out->id), "%s", (const char *)id);
    (void)kn_snprintf(out->name, sizeof(out->name), "%s", (const char *)name);
    (void)kn_snprintf(out->grade_band, sizeof(out->grade_band), "%s", (const char *)grade);
    (void)kn_snprintf(out->preferences_json, sizeof(out->preferences_json), "%s", (const char *)prefs);
    (void)kn_snprintf(out->created_at, sizeof(out->created_at), "%s", (const char *)created);
    (void)kn_snprintf(out->updated_at, sizeof(out->updated_at), "%s", (const char *)updated);
    return true;
}

bool kn_profile_create(KnDb *db, const char *name, const char *grade_band, const char *preferences_json,
                       KnProfile *out, KnError *err) {
    sqlite3_stmt *stmt = NULL;
    char id[KN_MAX_ID];
    char now[32];
    char clean_name[KN_MAX_NAME];
    const char *prefs = preferences_json != NULL ? preferences_json : "{}";
    int rc;
    if (db == NULL || db->handle == NULL || name == NULL || grade_band == NULL || out == NULL) {
        kn_error_set(err, "Invalid profile arguments");
        return false;
    }
    if (kn_snprintf(clean_name, sizeof(clean_name), "%s", name) < 0) {
        kn_error_set(err, "Profile name is too long");
        return false;
    }
    kn_trim(clean_name);
    if (clean_name[0] == '\0') {
        kn_error_set(err, "Profile name cannot be empty");
        return false;
    }
    if (!kn_grade_band_valid(grade_band)) {
        kn_error_set(err, "Unsupported grade band");
        return false;
    }
    if (!kn_validate_prefs(prefs, err)) {
        return false;
    }
    if (kn_uuid4(id, sizeof(id)) == NULL) {
        kn_error_set(err, "Unable to generate profile id");
        return false;
    }
    (void)kn_utc_now(now, sizeof(now));
    rc = sqlite3_prepare_v2(db->handle,
                            "INSERT INTO profiles (id,name,grade_band,preferences_json,created_at,updated_at) "
                            "VALUES (?,?,?,?,?,?)",
                            -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        kn_error_setf(err, "Database error", sqlite3_errmsg(db->handle));
        return false;
    }
    sqlite3_bind_text(stmt, 1, id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, clean_name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, grade_band, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 4, prefs, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 5, now, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 6, now, -1, SQLITE_TRANSIENT);
    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
        kn_error_setf(err, "Unable to create profile", sqlite3_errmsg(db->handle));
        return false;
    }
    return kn_profile_get(db, id, out, err);
}

bool kn_profile_get(KnDb *db, const char *id, KnProfile *out, KnError *err) {
    sqlite3_stmt *stmt = NULL;
    int rc;
    if (db == NULL || db->handle == NULL || id == NULL || out == NULL) {
        kn_error_set(err, "Invalid profile lookup");
        return false;
    }
    rc = sqlite3_prepare_v2(db->handle,
                            "SELECT id,name,grade_band,preferences_json,created_at,updated_at "
                            "FROM profiles WHERE id = ?",
                            -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        kn_error_setf(err, "Database error", sqlite3_errmsg(db->handle));
        return false;
    }
    sqlite3_bind_text(stmt, 1, id, -1, SQLITE_TRANSIENT);
    rc = sqlite3_step(stmt);
    if (rc == SQLITE_ROW) {
        bool ok = kn_profile_from_stmt(stmt, out);
        sqlite3_finalize(stmt);
        if (!ok) {
            kn_error_set(err, "Invalid profile record");
            return false;
        }
        kn_error_clear(err);
        return true;
    }
    sqlite3_finalize(stmt);
    kn_error_set(err, "Profile not found");
    return false;
}

bool kn_profile_list(KnDb *db, KnProfileList *out, KnError *err) {
    sqlite3_stmt *stmt = NULL;
    int rc;
    if (db == NULL || db->handle == NULL || out == NULL) {
        kn_error_set(err, "Invalid profile list request");
        return false;
    }
    out->count = 0U;
    rc = sqlite3_prepare_v2(db->handle,
                            "SELECT id,name,grade_band,preferences_json,created_at,updated_at "
                            "FROM profiles ORDER BY name, id",
                            -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        kn_error_setf(err, "Database error", sqlite3_errmsg(db->handle));
        return false;
    }
    while (out->count < (sizeof(out->items) / sizeof(out->items[0])) && (rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        if (!kn_profile_from_stmt(stmt, &out->items[out->count])) {
            sqlite3_finalize(stmt);
            kn_error_set(err, "Invalid profile record");
            return false;
        }
        out->count++;
    }
    if (rc == SQLITE_ROW) {
        rc = SQLITE_DONE;
    }
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
        kn_error_setf(err, "Unable to list profiles", sqlite3_errmsg(db->handle));
        return false;
    }
    kn_error_clear(err);
    return true;
}

bool kn_profile_update(KnDb *db, const char *id, const char *name, const char *grade_band,
                       const char *preferences_json, KnProfile *out, KnError *err) {
    KnProfile existing;
    sqlite3_stmt *stmt = NULL;
    char now[32];
    char clean_name[KN_MAX_NAME];
    const char *new_name;
    const char *new_grade;
    const char *new_prefs;
    int rc;
    if (!kn_profile_get(db, id, &existing, err)) {
        return false;
    }
    if (name != NULL) {
        if (kn_snprintf(clean_name, sizeof(clean_name), "%s", name) < 0) {
            kn_error_set(err, "Profile name is too long");
            return false;
        }
        kn_trim(clean_name);
        if (clean_name[0] == '\0') {
            kn_error_set(err, "Profile name cannot be empty");
            return false;
        }
        new_name = clean_name;
    } else {
        new_name = existing.name;
    }
    new_grade = grade_band != NULL ? grade_band : existing.grade_band;
    new_prefs = preferences_json != NULL ? preferences_json : existing.preferences_json;
    if (!kn_grade_band_valid(new_grade)) {
        kn_error_set(err, "Unsupported grade band");
        return false;
    }
    if (!kn_validate_prefs(new_prefs, err)) {
        return false;
    }
    (void)kn_utc_now(now, sizeof(now));
    rc = sqlite3_prepare_v2(db->handle,
                            "UPDATE profiles SET name=?, grade_band=?, preferences_json=?, updated_at=? WHERE id=?",
                            -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        kn_error_setf(err, "Database error", sqlite3_errmsg(db->handle));
        return false;
    }
    sqlite3_bind_text(stmt, 1, new_name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, new_grade, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, new_prefs, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 4, now, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 5, id, -1, SQLITE_TRANSIENT);
    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
        kn_error_setf(err, "Unable to update profile", sqlite3_errmsg(db->handle));
        return false;
    }
    return kn_profile_get(db, id, out, err);
}

bool kn_profile_delete(KnDb *db, const char *id, KnError *err) {
    sqlite3_stmt *stmt = NULL;
    int rc;
    if (db == NULL || db->handle == NULL || id == NULL) {
        kn_error_set(err, "Invalid profile delete request");
        return false;
    }
    rc = sqlite3_prepare_v2(db->handle, "DELETE FROM profiles WHERE id = ?", -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        kn_error_setf(err, "Database error", sqlite3_errmsg(db->handle));
        return false;
    }
    sqlite3_bind_text(stmt, 1, id, -1, SQLITE_TRANSIENT);
    rc = sqlite3_step(stmt);
    if (rc != SQLITE_DONE) {
        sqlite3_finalize(stmt);
        kn_error_setf(err, "Unable to delete profile", sqlite3_errmsg(db->handle));
        return false;
    }
    if (sqlite3_changes(db->handle) == 0) {
        sqlite3_finalize(stmt);
        kn_error_set(err, "Profile not found");
        return false;
    }
    sqlite3_finalize(stmt);
    kn_error_clear(err);
    return true;
}
