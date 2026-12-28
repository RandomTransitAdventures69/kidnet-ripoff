#include "db.h"

#include <stdio.h>
#include <string.h>

static const char *KN_SCHEMA_SQL =
    "PRAGMA foreign_keys = ON;"
    "CREATE TABLE IF NOT EXISTS profiles ("
    "  id TEXT PRIMARY KEY,"
    "  name TEXT NOT NULL,"
    "  grade_band TEXT NOT NULL,"
    "  preferences_json TEXT NOT NULL DEFAULT '{}',"
    "  created_at TEXT NOT NULL,"
    "  updated_at TEXT NOT NULL"
    ");"
    "CREATE TABLE IF NOT EXISTS profile_settings ("
    "  profile_id TEXT NOT NULL REFERENCES profiles(id) ON DELETE CASCADE,"
    "  key TEXT NOT NULL,"
    "  value_json TEXT NOT NULL,"
    "  PRIMARY KEY (profile_id, key)"
    ");"
    "CREATE TABLE IF NOT EXISTS lesson_attempts ("
    "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
    "  profile_id TEXT NOT NULL REFERENCES profiles(id) ON DELETE CASCADE,"
    "  lesson_id TEXT NOT NULL,"
    "  score REAL NOT NULL,"
    "  max_score REAL NOT NULL,"
    "  completed INTEGER NOT NULL CHECK (completed IN (0, 1)),"
    "  attempted_at TEXT NOT NULL"
    ");"
    "CREATE INDEX IF NOT EXISTS lesson_attempts_profile_lesson "
    "ON lesson_attempts(profile_id, lesson_id, attempted_at);"
    "CREATE TABLE IF NOT EXISTS screen_time_policies ("
    "  profile_id TEXT PRIMARY KEY REFERENCES profiles(id) ON DELETE CASCADE,"
    "  enabled INTEGER NOT NULL CHECK (enabled IN (0, 1)),"
    "  daily_limit_minutes INTEGER CHECK (daily_limit_minutes IS NULL OR daily_limit_minutes >= 0),"
    "  updated_at TEXT NOT NULL"
    ");"
    "CREATE TABLE IF NOT EXISTS activity_events ("
    "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
    "  profile_id TEXT NOT NULL REFERENCES profiles(id) ON DELETE CASCADE,"
    "  event_type TEXT NOT NULL,"
    "  duration_seconds INTEGER NOT NULL CHECK (duration_seconds >= 0),"
    "  occurred_at TEXT NOT NULL"
    ");"
    "CREATE INDEX IF NOT EXISTS activity_events_profile_time "
    "ON activity_events(profile_id, occurred_at);";

bool kn_db_open(KnDb *db, const char *path, KnError *err) {
    char dir[KN_MAX_PATH];
    const char *slash;
    if (db == NULL || path == NULL) {
        kn_error_set(err, "Invalid database arguments");
        return false;
    }
    db->handle = NULL;
    db->path[0] = '\0';
    if (kn_snprintf(db->path, sizeof(db->path), "%s", path) < 0) {
        kn_error_set(err, "Database path is too long");
        return false;
    }
    slash = strrchr(db->path, '/');
    if (slash != NULL) {
        size_t len = (size_t)(slash - db->path);
        if (len >= sizeof(dir)) {
            kn_error_set(err, "Database directory path is too long");
            return false;
        }
        memcpy(dir, db->path, len);
        dir[len] = '\0';
        if (!kn_mkdir_p(dir)) {
            kn_error_set(err, "Unable to create database directory");
            return false;
        }
    }
    if (sqlite3_open(db->path, &db->handle) != SQLITE_OK) {
        kn_error_setf(err, "Unable to open database", sqlite3_errmsg(db->handle));
        sqlite3_close(db->handle);
        db->handle = NULL;
        return false;
    }
    (void)kn_db_exec(db, "PRAGMA foreign_keys = ON;", err);
    kn_error_clear(err);
    return true;
}

void kn_db_close(KnDb *db) {
    if (db == NULL) {
        return;
    }
    if (db->handle != NULL) {
        sqlite3_close(db->handle);
        db->handle = NULL;
    }
}

bool kn_db_exec(KnDb *db, const char *sql, KnError *err) {
    char *msg = NULL;
    int rc;
    if (db == NULL || db->handle == NULL || sql == NULL) {
        kn_error_set(err, "Database is not open");
        return false;
    }
    rc = sqlite3_exec(db->handle, sql, NULL, NULL, &msg);
    if (rc != SQLITE_OK) {
        kn_error_setf(err, "Database error", msg != NULL ? msg : sqlite3_errmsg(db->handle));
        sqlite3_free(msg);
        return false;
    }
    kn_error_clear(err);
    return true;
}

bool kn_db_init(KnDb *db, KnError *err) {
    return kn_db_exec(db, KN_SCHEMA_SQL, err);
}
