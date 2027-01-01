#ifndef KIDNET_UI_H
#define KIDNET_UI_H

#include <gtk/gtk.h>

#include "content.h"
#include "db.h"
#include "games.h"
#include "settings.h"
#include "util.h"

typedef struct {
    char data_dir[KN_MAX_PATH];
    char content_dir[KN_MAX_PATH];
    char settings_path[KN_MAX_PATH];
    char db_path[KN_MAX_PATH];
    char banner_path[KN_MAX_PATH];
} KnAppPaths;

typedef struct {
    KnAppPaths paths;
    KnDb db;
    KnSettings settings;
    KnContentStore content;
    KnGameRegistry games;
    bool windowed;
    char active_profile_id[KN_MAX_ID];
    int64_t lesson_started_epoch;
    char active_lesson_id[KN_MAX_ID];
    char active_template_id[KN_MAX_ID];
} KnApp;

int kn_ui_run(int argc, char **argv, KnApp *app);

#endif
