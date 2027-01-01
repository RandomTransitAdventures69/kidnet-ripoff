#include "parent.h"

#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "profile.h"

static bool kn_valid_event(const char *event_type) {
    return kn_streq(event_type, "lesson_started") ||
           kn_streq(event_type, "lesson_completed") ||
           kn_streq(event_type, "game_started") ||
           kn_streq(event_type, "session_ended");
}

static bool kn_profile_exists(KnDb *db, const char *profile_id, KnError *err) {
    KnProfile profile;
    return kn_profile_get(db, profile_id, &profile, err);
}

bool kn_parent_set_policy(KnDb *db, const char *profile_id, bool enabled, int daily_limit_minutes, KnScreenTimePolicy *out, KnError *err) {
    sqlite3_stmt *stmt = NULL;
    char now[32];
    int rc;
    if (db == NULL || db->handle == NULL || profile_id == NULL || out == NULL) {
        kn_error_set(err, "Invalid policy arguments");
        return false;
    }
    if (!kn_profile_exists(db, profile_id, err)) {
        return false;
    }
    if (daily_limit_minutes < -1 || daily_limit_minutes > INT_MAX / 60) {
        kn_error_set(err, "Daily limit must be a non-negative integer (or -1 for no limit)");
        return false;
    }
    (void)kn_utc_now(now, sizeof(now));
    rc = sqlite3_prepare_v2(db->handle,
                            "INSERT INTO screen_time_policies(profile_id,enabled,daily_limit_minutes,updated_at) "
                            "VALUES (?,?,?,?) "
                            "ON CONFLICT(profile_id) DO UPDATE SET enabled=excluded.enabled, "
                            "daily_limit_minutes=excluded.daily_limit_minutes, updated_at=excluded.updated_at",
                            -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        kn_error_setf(err, "Database error", sqlite3_errmsg(db->handle));
        return false;
    }
    sqlite3_bind_text(stmt, 1, profile_id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 2, enabled ? 1 : 0);
    if (daily_limit_minutes < 0) {
        sqlite3_bind_null(stmt, 3);
    } else {
        sqlite3_bind_int(stmt, 3, daily_limit_minutes);
    }
    sqlite3_bind_text(stmt, 4, now, -1, SQLITE_TRANSIENT);
    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
        kn_error_setf(err, "Unable to save screen-time policy", sqlite3_errmsg(db->handle));
        return false;
    }
    return kn_parent_get_policy(db, profile_id, out, err);
}

bool kn_parent_get_policy(KnDb *db, const char *profile_id, KnScreenTimePolicy *out, KnError *err) {
    sqlite3_stmt *stmt = NULL;
    int rc;
    if (db == NULL || db->handle == NULL || profile_id == NULL || out == NULL) {
        kn_error_set(err, "Invalid policy request");
        return false;
    }
    rc = sqlite3_prepare_v2(db->handle,
                            "SELECT profile_id,enabled,daily_limit_minutes,updated_at FROM screen_time_policies WHERE profile_id=?",
                            -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        kn_error_setf(err, "Database error", sqlite3_errmsg(db->handle));
        return false;
    }
    sqlite3_bind_text(stmt, 1, profile_id, -1, SQLITE_TRANSIENT);
    rc = sqlite3_step(stmt);
    if (rc == SQLITE_ROW) {
        const unsigned char *pid = sqlite3_column_text(stmt, 0);
        int enabled = sqlite3_column_int(stmt, 1);
        int limit = sqlite3_column_type(stmt, 2) == SQLITE_NULL ? -1 : sqlite3_column_int(stmt, 2);
        const unsigned char *updated = sqlite3_column_text(stmt, 3);
        (void)kn_snprintf(out->profile_id, sizeof(out->profile_id), "%s", pid != NULL ? (const char *)pid : profile_id);
        out->enabled = enabled != 0;
        out->daily_limit_minutes = limit;
        (void)kn_snprintf(out->updated_at, sizeof(out->updated_at), "%s", updated != NULL ? (const char *)updated : "");
        sqlite3_finalize(stmt);
        kn_error_clear(err);
        return true;
    }
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
        kn_error_setf(err, "Unable to read policy", sqlite3_errmsg(db->handle));
        return false;
    }
    if (!kn_profile_exists(db, profile_id, err)) {
        return false;
    }
    (void)kn_snprintf(out->profile_id, sizeof(out->profile_id), "%s", profile_id);
    out->enabled = false;
    out->daily_limit_minutes = -1;
    out->updated_at[0] = '\0';
    kn_error_clear(err);
    return true;
}

bool kn_parent_record_activity(KnDb *db, const char *profile_id, const char *event_type, int duration_seconds, KnError *err) {
    sqlite3_stmt *stmt = NULL;
    char now[32];
    int rc;
    if (db == NULL || db->handle == NULL || profile_id == NULL || event_type == NULL) {
        kn_error_set(err, "Invalid activity arguments");
        return false;
    }
    if (!kn_profile_exists(db, profile_id, err)) {
        return false;
    }
    if (!kn_valid_event(event_type)) {
        kn_error_set(err, "Unsupported activity type");
        return false;
    }
    if (duration_seconds < 0) {
        kn_error_set(err, "duration_seconds must be a non-negative integer");
        return false;
    }
    (void)kn_utc_now(now, sizeof(now));
    rc = sqlite3_prepare_v2(db->handle,
                            "INSERT INTO activity_events(profile_id,event_type,duration_seconds,occurred_at) VALUES (?,?,?,?)",
                            -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        kn_error_setf(err, "Database error", sqlite3_errmsg(db->handle));
        return false;
    }
    sqlite3_bind_text(stmt, 1, profile_id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, event_type, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 3, duration_seconds);
    sqlite3_bind_text(stmt, 4, now, -1, SQLITE_TRANSIENT);
    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
        kn_error_setf(err, "Unable to record activity", sqlite3_errmsg(db->handle));
        return false;
    }
    kn_error_clear(err);
    return true;
}

bool kn_parent_list_activity(KnDb *db, const char *profile_id, size_t limit, KnActivityList *out, KnError *err) {
    sqlite3_stmt *stmt = NULL;
    int rc;
    if (db == NULL || db->handle == NULL || profile_id == NULL || out == NULL) {
        kn_error_set(err, "Invalid activity list request");
        return false;
    }
    if (!kn_profile_exists(db, profile_id, err)) {
        return false;
    }
    if (limit == 0U) {
        kn_error_set(err, "limit must be a positive integer");
        return false;
    }
    out->count = 0U;
    rc = sqlite3_prepare_v2(db->handle,
                            "SELECT profile_id,event_type,duration_seconds,occurred_at FROM activity_events "
                            "WHERE profile_id=? ORDER BY occurred_at DESC, id DESC LIMIT ?",
                            -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        kn_error_setf(err, "Database error", sqlite3_errmsg(db->handle));
        return false;
    }
    if (limit > (sizeof(out->items) / sizeof(out->items[0]))) {
        limit = (sizeof(out->items) / sizeof(out->items[0]));
    }
    sqlite3_bind_text(stmt, 1, profile_id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 2, (sqlite3_int64)limit);
    while (out->count < (sizeof(out->items) / sizeof(out->items[0])) && (rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        KnActivityEvent *ev;
        const unsigned char *pid;
        const unsigned char *type;
        const unsigned char *at;
        ev = &out->items[out->count++];
        pid = sqlite3_column_text(stmt, 0);
        type = sqlite3_column_text(stmt, 1);
        ev->duration_seconds = sqlite3_column_int(stmt, 2);
        at = sqlite3_column_text(stmt, 3);
        (void)kn_snprintf(ev->profile_id, sizeof(ev->profile_id), "%s", pid != NULL ? (const char *)pid : "");
        (void)kn_snprintf(ev->event_type, sizeof(ev->event_type), "%s", type != NULL ? (const char *)type : "");
        (void)kn_snprintf(ev->occurred_at, sizeof(ev->occurred_at), "%s", at != NULL ? (const char *)at : "");
    }
    if (rc == SQLITE_ROW) {
        rc = SQLITE_DONE;
    }
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
        kn_error_setf(err, "Unable to list activity", sqlite3_errmsg(db->handle));
        return false;
    }
    kn_error_clear(err);
    return true;
}

static bool kn_gmtime_safe(time_t t, struct tm *out) {
#if defined(_POSIX_THREAD_SAFE_FUNCTIONS)
    return gmtime_r(&t, out) != NULL;
#else
    struct tm *tmp = gmtime(&t);
    if (tmp == NULL) return false;
    *out = *tmp;
    return true;
#endif
}

static void kn_today_range_utc(char *start, size_t start_size, char *end, size_t end_size) {
    time_t now = time(NULL);
    struct tm tmv;
    struct tm end_tm;
    time_t start_epoch;
    time_t end_epoch;
    memset(&tmv, 0, sizeof(tmv));
    memset(&end_tm, 0, sizeof(end_tm));
    if (!kn_gmtime_safe(now, &tmv)) {
        now = 0;
        (void)kn_gmtime_safe(now, &tmv);
    }
    start_epoch = now - (time_t)((tmv.tm_hour * 3600) + (tmv.tm_min * 60) + tmv.tm_sec);
    end_epoch = start_epoch + 86400;
    (void)kn_gmtime_safe(end_epoch, &end_tm);
    (void)snprintf(start, start_size, "%04d-%02d-%02dT00:00:00+00:00", tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday);
    (void)snprintf(end, end_size, "%04d-%02d-%02dT00:00:00+00:00", end_tm.tm_year + 1900, end_tm.tm_mon + 1, end_tm.tm_mday);
}

bool kn_parent_status_today(KnDb *db, const char *profile_id, KnScreenTimeStatus *out, KnError *err) {
    KnScreenTimePolicy policy;
    sqlite3_stmt *stmt = NULL;
    char start[32];
    char end[32];
    int used = 0;
    int rc;
    if (db == NULL || db->handle == NULL || profile_id == NULL || out == NULL) {
        kn_error_set(err, "Invalid status request");
        return false;
    }
    if (!kn_parent_get_policy(db, profile_id, &policy, err)) {
        return false;
    }
    kn_today_range_utc(start, sizeof(start), end, sizeof(end));
    rc = sqlite3_prepare_v2(db->handle,
                            "SELECT COALESCE(SUM(duration_seconds),0) FROM activity_events "
                            "WHERE profile_id=? AND occurred_at >= ? AND occurred_at < ?",
                            -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        kn_error_setf(err, "Database error", sqlite3_errmsg(db->handle));
        return false;
    }
    sqlite3_bind_text(stmt, 1, profile_id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, start, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, end, -1, SQLITE_TRANSIENT);
    rc = sqlite3_step(stmt);
    if (rc == SQLITE_ROW) {
        used = sqlite3_column_int(stmt, 0);
    }
    sqlite3_finalize(stmt);
    if (rc != SQLITE_ROW && rc != SQLITE_DONE) {
        kn_error_setf(err, "Unable to compute screen-time status", sqlite3_errmsg(db->handle));
        return false;
    }
    out->used_seconds = used;
    if (policy.enabled && policy.daily_limit_minutes >= 0) {
        out->limit_seconds = policy.daily_limit_minutes * 60;
        out->remaining_seconds = out->limit_seconds - used;
        if (out->remaining_seconds < 0) out->remaining_seconds = 0;
        out->allowed = used < out->limit_seconds;
    } else {
        out->limit_seconds = -1;
        out->remaining_seconds = -1;
        out->allowed = true;
    }
    kn_error_clear(err);
    return true;
}
