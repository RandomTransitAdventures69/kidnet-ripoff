#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

#include "content.h"
#include "db.h"
#include "settings.h"
#include "ui.h"
#include "util.h"

static void kn_usage(const char *prog) {
    fprintf(stderr,
            "Usage: %s [--data-dir PATH] [--content-dir PATH]\n"
            "\n"
            "KidNet C17/GTK4 - offline learning app for kids.\n",
            prog);
}

static bool kn_resolve_paths(KnApp *app, const char *data_dir_arg, const char *content_dir_arg, KnError *err) {
    char cwd[KN_MAX_PATH];
    const char *env_data = getenv("KIDNET_DATA_DIR");
    const char *env_content = getenv("KIDNET_CONTENT_DIR");

    if (data_dir_arg != NULL && data_dir_arg[0] != '\0') {
        (void)kn_snprintf(app->paths.data_dir, sizeof(app->paths.data_dir), "%s", data_dir_arg);
    } else if (env_data != NULL && env_data[0] != '\0') {
        (void)kn_snprintf(app->paths.data_dir, sizeof(app->paths.data_dir), "%s", env_data);
    } else {
        if (!kn_default_data_dir(app->paths.data_dir, sizeof(app->paths.data_dir))) {
            kn_error_set(err, "Unable to resolve data directory");
            return false;
        }
    }

    if (content_dir_arg != NULL && content_dir_arg[0] != '\0') {
        (void)kn_snprintf(app->paths.content_dir, sizeof(app->paths.content_dir), "%s", content_dir_arg);
    } else if (env_content != NULL && env_content[0] != '\0') {
        (void)kn_snprintf(app->paths.content_dir, sizeof(app->paths.content_dir), "%s", env_content);
    } else {
        bool found = false;
        if (getcwd(cwd, sizeof(cwd)) == NULL) {
            (void)kn_snprintf(cwd, sizeof(cwd), ".");
        }
        if (!kn_path_join(app->paths.content_dir, sizeof(app->paths.content_dir), cwd, "content_samples")) {
            kn_error_set(err, "Unable to resolve content directory");
            return false;
        }
        {
            DIR *dp = opendir(app->paths.content_dir);
            if (dp != NULL) {
                closedir(dp);
                found = true;
            }
        }
        if (!found) {
            /* Try relative to executable location (e.g. build/kidnet -> ../content_samples) */
            char exe_path[KN_MAX_PATH];
            char exe_dir[KN_MAX_PATH];
            exe_path[0] = '\0';
#ifdef __APPLE__
            {
                uint32_t size = (uint32_t)sizeof(exe_path);
                if (_NSGetExecutablePath(exe_path, &size) != 0) {
                    exe_path[0] = '\0';
                }
            }
#else
            {
                ssize_t n = readlink("/proc/self/exe", exe_path, sizeof(exe_path) - 1U);
                if (n > 0) {
                    exe_path[n] = '\0';
                }
            }
#endif
            if (exe_path[0] != '\0') {
                char *slash = strrchr(exe_path, '/');
                if (slash != NULL) {
                    size_t len = (size_t)(slash - exe_path);
                    if (len < sizeof(exe_dir)) {
                        char candidate[KN_MAX_PATH];
                        memcpy(exe_dir, exe_path, len);
                        exe_dir[len] = '\0';
                        if (kn_path_join(candidate, sizeof(candidate), exe_dir, "../content_samples")) {
                            DIR *dp = opendir(candidate);
                            if (dp != NULL) {
                                closedir(dp);
                                (void)kn_snprintf(app->paths.content_dir, sizeof(app->paths.content_dir), "%s", candidate);
                                found = true;
                            }
                        }
                    }
                }
            }
        }
    }

    if (!kn_mkdir_p(app->paths.data_dir)) {
        kn_error_set(err, "Unable to create data directory");
        return false;
    }
    if (!kn_path_join(app->paths.settings_path, sizeof(app->paths.settings_path), app->paths.data_dir, "settings.json")) {
        kn_error_set(err, "Unable to resolve settings path");
        return false;
    }
    if (!kn_path_join(app->paths.db_path, sizeof(app->paths.db_path), app->paths.data_dir, "kidnet.sqlite3")) {
        kn_error_set(err, "Unable to resolve database path");
        return false;
    }
    kn_error_clear(err);
    return true;
}

int main(int argc, char **argv) {
    KnApp app;
    KnError err;
    const char *data_dir = NULL;
    const char *content_dir = NULL;
    int i;
    int gtk_argc = 0;
    char *gtk_argv[16];

    memset(&app, 0, sizeof(app));
    kn_settings_default(&app.settings);
    kn_content_store_init(&app.content);

    gtk_argv[gtk_argc++] = argv[0];
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            kn_usage(argv[0]);
            return 0;
        } else if (strcmp(argv[i], "--data-dir") == 0 && i + 1 < argc) {
            data_dir = argv[++i];
        } else if (strncmp(argv[i], "--data-dir=", 11) == 0) {
            data_dir = argv[i] + 11;
        } else if (strcmp(argv[i], "--content-dir") == 0 && i + 1 < argc) {
            content_dir = argv[++i];
        } else if (strncmp(argv[i], "--content-dir=", 14) == 0) {
            content_dir = argv[i] + 14;
        } else {
            /* pass unknown args through to GTK if room */
            if (gtk_argc < (int)(sizeof(gtk_argv) / sizeof(gtk_argv[0])) - 1) {
                gtk_argv[gtk_argc++] = argv[i];
            } else {
                fprintf(stderr, "Unknown or too many arguments: %s\n", argv[i]);
                kn_usage(argv[0]);
                return 2;
            }
        }
    }
    gtk_argv[gtk_argc] = NULL;

    if (!kn_resolve_paths(&app, data_dir, content_dir, &err)) {
        fprintf(stderr, "Error: %s\n", err.message);
        return 1;
    }
    if (!kn_db_open(&app.db, app.paths.db_path, &err)) {
        fprintf(stderr, "Error: %s\n", err.message);
        return 1;
    }
    if (!kn_db_init(&app.db, &err)) {
        fprintf(stderr, "Error: %s\n", err.message);
        kn_db_close(&app.db);
        return 1;
    }
    if (!kn_settings_load(app.paths.settings_path, &app.settings, &err)) {
        fprintf(stderr, "Warning: %s\n", err.message);
        kn_settings_default(&app.settings);
    }
    if (!kn_content_load_dir(app.paths.content_dir, &app.content, &err)) {
        fprintf(stderr, "Error: %s\n", err.message);
        kn_db_close(&app.db);
        return 1;
    }

    {
        int status = kn_ui_run(gtk_argc, gtk_argv, &app);
        kn_db_close(&app.db);
        kn_content_store_free(&app.content);
        return status;
    }
}
