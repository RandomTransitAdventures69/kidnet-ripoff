#include "progress.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "profile.h"

static bool kn_profile_exists(KnDb *db, const char *profile_id, KnError *err) {
    KnProfile profile;
    return kn_profile_get(db, profile_id, &profile, err);
}

bool kn_progress_record(KnDb *db, const char *profile_id, const char *lesson_id, double score, double max_score,
                        bool completed, KnAttempt *out, KnError *err) {
    sqlite3_stmt *stmt = NULL;
    char now[32];
    int rc;
    if (db == NULL || db->handle == NULL || profile_id == NULL || lesson_id == NULL || out == NULL) {
        kn_error_set(err, "Invalid progress arguments");
        return false;
    }
    if (!kn_profile_exists(db, profile_id, err)) {
        return false;
    }
    {
        char clean_lesson[KN_MAX_ID];
        if (kn_snprintf(clean_lesson, sizeof(clean_lesson), "%s", lesson_id) < 0) {
            kn_error_set(err, "Lesson id is too long");
            return false;
        }
        kn_trim(clean_lesson);
        if (clean_lesson[0] == '\0') {
            kn_error_set(err, "Lesson id cannot be empty");
            return false;
        }
    }
    if (!isfinite(score) || !isfinite(max_score) || max_score <= 0.0 || score < 0.0 || score > max_score) {
        kn_error_set(err, "Score must be between zero and a positive maximum score");
        return false;
    }
    (void)kn_utc_now(now, sizeof(now));
    rc = sqlite3_prepare_v2(db->handle,
                            "INSERT INTO lesson_attempts (profile_id,lesson_id,score,max_score,completed,attempted_at) "
                            "VALUES (?,?,?,?,?,?)",
                            -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        kn_error_setf(err, "Database error", sqlite3_errmsg(db->handle));
        return false;
    }
    sqlite3_bind_text(stmt, 1, profile_id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, lesson_id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_double(stmt, 3, score);
    sqlite3_bind_double(stmt, 4, max_score);
    sqlite3_bind_int(stmt, 5, completed ? 1 : 0);
    sqlite3_bind_text(stmt, 6, now, -1, SQLITE_TRANSIENT);
    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
        kn_error_setf(err, "Unable to record attempt", sqlite3_errmsg(db->handle));
        return false;
    }
    out->id = sqlite3_last_insert_rowid(db->handle);
    (void)kn_snprintf(out->profile_id, sizeof(out->profile_id), "%s", profile_id);
    (void)kn_snprintf(out->lesson_id, sizeof(out->lesson_id), "%s", lesson_id);
    out->score = score;
    out->max_score = max_score;
    out->completed = completed;
    (void)kn_snprintf(out->attempted_at, sizeof(out->attempted_at), "%s", now);
    kn_error_clear(err);
    return true;
}

bool kn_progress_list(KnDb *db, const char *profile_id, const char *lesson_id, KnAttemptList *out, KnError *err) {
    sqlite3_stmt *stmt = NULL;
    const char *sql_all = "SELECT id,profile_id,lesson_id,score,max_score,completed,attempted_at "
                          "FROM lesson_attempts WHERE profile_id=? ORDER BY attempted_at,id";
    const char *sql_one = "SELECT id,profile_id,lesson_id,score,max_score,completed,attempted_at "
                          "FROM lesson_attempts WHERE profile_id=? AND lesson_id=? ORDER BY attempted_at,id";
    int rc;
    if (db == NULL || db->handle == NULL || profile_id == NULL || out == NULL) {
        kn_error_set(err, "Invalid progress list request");
        return false;
    }
    if (!kn_profile_exists(db, profile_id, err)) {
        return false;
    }
    out->count = 0U;
    rc = sqlite3_prepare_v2(db->handle, lesson_id != NULL ? sql_one : sql_all, -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        kn_error_setf(err, "Database error", sqlite3_errmsg(db->handle));
        return false;
    }
    sqlite3_bind_text(stmt, 1, profile_id, -1, SQLITE_TRANSIENT);
    if (lesson_id != NULL) {
        sqlite3_bind_text(stmt, 2, lesson_id, -1, SQLITE_TRANSIENT);
    }
    while (out->count < (sizeof(out->items) / sizeof(out->items[0])) && (rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        KnAttempt *a;
        const unsigned char *pid;
        const unsigned char *lid;
        const unsigned char *at;
        a = &out->items[out->count++];
        a->id = sqlite3_column_int64(stmt, 0);
        pid = sqlite3_column_text(stmt, 1);
        lid = sqlite3_column_text(stmt, 2);
        a->score = sqlite3_column_double(stmt, 3);
        a->max_score = sqlite3_column_double(stmt, 4);
        a->completed = sqlite3_column_int(stmt, 5) != 0;
        at = sqlite3_column_text(stmt, 6);
        (void)kn_snprintf(a->profile_id, sizeof(a->profile_id), "%s", pid != NULL ? (const char *)pid : "");
        (void)kn_snprintf(a->lesson_id, sizeof(a->lesson_id), "%s", lid != NULL ? (const char *)lid : "");
        (void)kn_snprintf(a->attempted_at, sizeof(a->attempted_at), "%s", at != NULL ? (const char *)at : "");
    }
    if (rc == SQLITE_ROW) {
        rc = SQLITE_DONE;
    }
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
        kn_error_setf(err, "Unable to list attempts", sqlite3_errmsg(db->handle));
        return false;
    }
    kn_error_clear(err);
    return true;
}

bool kn_progress_completed(KnDb *db, const char *profile_id, char ids[][KN_MAX_ID], size_t max_ids,
                           size_t *out_count, KnError *err) {
    sqlite3_stmt *stmt = NULL;
    int rc;
    size_t count = 0U;
    size_t stored = 0U;
    if (db == NULL || db->handle == NULL || profile_id == NULL || out_count == NULL) {
        kn_error_set(err, "Invalid completion request");
        return false;
    }
    if (!kn_profile_exists(db, profile_id, err)) {
        return false;
    }
    *out_count = 0U;
    rc = sqlite3_prepare_v2(db->handle,
                            "SELECT DISTINCT lesson_id FROM lesson_attempts WHERE profile_id=? AND completed=1 ORDER BY lesson_id",
                            -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        kn_error_setf(err, "Database error", sqlite3_errmsg(db->handle));
        return false;
    }
    sqlite3_bind_text(stmt, 1, profile_id, -1, SQLITE_TRANSIENT);
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        const unsigned char *lid = sqlite3_column_text(stmt, 0);
        if (lid != NULL) {
            count++;
            if (stored < max_ids && ids != NULL) {
                if (kn_snprintf(ids[stored], KN_MAX_ID, "%s", (const char *)lid) >= 0) {
                    stored++;
                }
            }
        }
    }
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
        kn_error_setf(err, "Unable to list completed lessons", sqlite3_errmsg(db->handle));
        return false;
    }
    *out_count = count;
    kn_error_clear(err);
    return true;
}

bool kn_progress_is_completed(KnDb *db, const char *profile_id, const char *lesson_id, bool *out_completed, KnError *err) {
    sqlite3_stmt *stmt = NULL;
    int rc;
    if (db == NULL || db->handle == NULL || profile_id == NULL || lesson_id == NULL || out_completed == NULL) {
        kn_error_set(err, "Invalid completion check");
        return false;
    }
    *out_completed = false;
    rc = sqlite3_prepare_v2(db->handle,
                            "SELECT 1 FROM lesson_attempts WHERE profile_id=? AND lesson_id=? AND completed=1 LIMIT 1",
                            -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        kn_error_setf(err, "Database error", sqlite3_errmsg(db->handle));
        return false;
    }
    sqlite3_bind_text(stmt, 1, profile_id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, lesson_id, -1, SQLITE_TRANSIENT);
    rc = sqlite3_step(stmt);
    if (rc == SQLITE_ROW) {
        *out_completed = true;
        sqlite3_finalize(stmt);
        kn_error_clear(err);
        return true;
    }
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
        kn_error_setf(err, "Unable to check completion", sqlite3_errmsg(db->handle));
        return false;
    }
    kn_error_clear(err);
    return true;
}
