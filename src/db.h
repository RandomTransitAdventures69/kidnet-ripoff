#ifndef KIDNET_DB_H
#define KIDNET_DB_H

#include <stdbool.h>
#include <sqlite3.h>

#include "util.h"

typedef struct {
    sqlite3 *handle;
    char path[KN_MAX_PATH];
} KnDb;

bool kn_db_open(KnDb *db, const char *path, KnError *err);
void kn_db_close(KnDb *db);
bool kn_db_init(KnDb *db, KnError *err);
bool kn_db_exec(KnDb *db, const char *sql, KnError *err);

#endif
