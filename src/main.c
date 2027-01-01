#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

#include "content.h"
#include "db.h"
#include "games.h"
#include "settings.h"
#include "ui.h"
#include "util.h"

static void kn_usage(const char *prog) {
    fprintf(stderr,
            "Usage: %s [--data-dir PATH] [--content-dir PATH] [--windowed]\n"
            "\n"
            "KidNet - native C17 and GTK 4 offline learning app for kids.\n"
            "\n"
            "Options:\n"
            "  --data-dir PATH     Local data directory (default: $XDG_DATA_HOME/you-support-sotoa or ~/.local/share/you-support-sotoa)\n"
            "  --content-dir PATH  Directory containing lesson template JSON files (default: ./content_samples)\n"
            "  --windowed          Open in a normal 1180x780 window instead of full screen\n"
            "  -h, --help          Show this help message\n"
            "\n"
            "Environment: KIDNET_DATA_DIR and KIDNET_CONTENT_DIR override default directories.\n",
            prog);
}

static bool kn_expand_user(char *out, size_t out_size, const char *path) {
    if (path == NULL) return false;
    if (path[0] == '~' && (path[1] == '/' || path[1] == '\0')) {
        if (path[1] == '\0') {
            return kn_snprintf(out, out_size, "%s", kn_home_dir()) >= 0;
        }
        return kn_snprintf(out, out_size, "%s/%s", kn_home_dir(), path + 2) >= 0;
    }
    return kn_snprintf(out, out_size, "%s", path) >= 0;
}

static bool kn_exe_dir(char *out, size_t out_size) {
    char exe_path[KN_MAX_PATH];
    char *slash;
    size_t len;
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
    if (exe_path[0] == '\0') return false;
    slash = strrchr(exe_path, '/');
    if (slash == NULL) return false;
    len = (size_t)(slash - exe_path);
    if (len == 0U || len >= out_size) return false;
    memcpy(out, exe_path, len);
    out[len] = '\0';
    return true;
}

static bool kn_find_relative_to_exe(const char *rel_suffix, char *out, size_t out_size) {
    char exe_dir[KN_MAX_PATH];
    char candidate[KN_MAX_PATH];
    if (!kn_exe_dir(exe_dir, sizeof(exe_dir))) return false;
    if (!kn_path_join(candidate, sizeof(candidate), exe_dir, rel_suffix)) return false;
    if (!kn_path_is_dir(candidate)) return false;
    return kn_snprintf(out, out_size, "%s", candidate) >= 0;
}

static bool kn_resolve_paths(KnApp *app, const char *data_dir_arg, const char *content_dir_arg, KnError *err) {
    char cwd[KN_MAX_PATH];
    const char *env_data = getenv("KIDNET_DATA_DIR");
    const char *env_content = getenv("KIDNET_CONTENT_DIR");
    if (data_dir_arg != NULL && data_dir_arg[0] != '\0') {
        if (!kn_expand_user(app->paths.data_dir, sizeof(app->paths.data_dir), data_dir_arg)) goto too_long;
    } else if (env_data != NULL && env_data[0] != '\0') {
        if (!kn_expand_user(app->paths.data_dir, sizeof(app->paths.data_dir), env_data)) goto too_long;
    } else {
        if (!kn_default_data_dir(app->paths.data_dir, sizeof(app->paths.data_dir))) {
            kn_error_set(err, "Unable to resolve data directory");
            return false;
        }
    }

    if (content_dir_arg != NULL && content_dir_arg[0] != '\0') {
        if (!kn_expand_user(app->paths.content_dir, sizeof(app->paths.content_dir), content_dir_arg)) goto too_long;
        if (!kn_mkdir_p(app->paths.content_dir)) {
            kn_error_set(err, "Unable to create content directory");
            return false;
        }
    } else if (env_content != NULL && env_content[0] != '\0') {
        if (!kn_expand_user(app->paths.content_dir, sizeof(app->paths.content_dir), env_content)) goto too_long;
        if (!kn_mkdir_p(app->paths.content_dir)) {
            kn_error_set(err, "Unable to create content directory");
            return false;
        }
    } else {
        if (getcwd(cwd, sizeof(cwd)) == NULL) {
            (void)kn_snprintf(cwd, sizeof(cwd), ".");
        }
        if (!kn_path_join(app->paths.content_dir, sizeof(app->paths.content_dir), cwd, "content_samples")) goto too_long;
        if (kn_path_is_dir(app->paths.content_dir)) {
            } else if (kn_find_relative_to_exe("../content_samples", app->paths.content_dir, sizeof(app->paths.content_dir)) ||
                   kn_find_relative_to_exe("../../content_samples", app->paths.content_dir, sizeof(app->paths.content_dir))) {
            } else {
            if (!kn_path_join(app->paths.content_dir, sizeof(app->paths.content_dir), app->paths.data_dir, "content")) goto too_long;
            if (!kn_mkdir_p(app->paths.content_dir)) {
                kn_error_set(err, "Unable to create fallback content directory");
                return false;
            }
        }
    }

    if (!kn_mkdir_p(app->paths.data_dir)) {
        kn_error_set(err, "Unable to create data directory");
        return false;
    }
    if (!kn_path_join(app->paths.settings_path, sizeof(app->paths.settings_path), app->paths.data_dir, "settings.json")) goto too_long;
    if (!kn_path_join(app->paths.db_path, sizeof(app->paths.db_path), app->paths.data_dir, "data.sqlite3")) goto too_long;

    /* Resolve the bundled home banner SVG if present. */
    app->paths.banner_path[0] = '\0';
    if (getcwd(cwd, sizeof(cwd)) == NULL) {
        (void)kn_snprintf(cwd, sizeof(cwd), ".");
    }
    {
        char rel[KN_MAX_PATH];
        char cand[KN_MAX_PATH];
        if (kn_path_join(rel, sizeof(rel), "frontend/assets", "kidnet-cd-world.svg") &&
            kn_path_join(cand, sizeof(cand), cwd, rel) && kn_path_is_file(cand)) {
            (void)kn_snprintf(app->paths.banner_path, sizeof(app->paths.banner_path), "%s", cand);
        } else {
            const char *ups[] = { "../frontend/assets/kidnet-cd-world.svg", "../../frontend/assets/kidnet-cd-world.svg" };
            size_t i;
            char exe_dir[KN_MAX_PATH];
            if (kn_exe_dir(exe_dir, sizeof(exe_dir))) {
                for (i = 0U; i < sizeof(ups) / sizeof(ups[0]); i++) {
                    if (kn_path_join(cand, sizeof(cand), exe_dir, ups[i]) && kn_path_is_file(cand)) {
                        (void)kn_snprintf(app->paths.banner_path, sizeof(app->paths.banner_path), "%s", cand);
                        break;
                    }
                }
            }
        }
    }

    kn_error_clear(err);
    return true;

too_long:
    kn_error_set(err, "Configured path is too long");
    return false;
}

int main(int argc, char **argv) {
    KnApp app;
    KnError err;
    const char *data_dir = NULL;
    const char *content_dir = NULL;
    int i;
    int gtk_argc = 0;
    char *gtk_argv[32];

    memset(&app, 0, sizeof(app));
    kn_settings_default(&app.settings);
    kn_content_store_init(&app.content);
    kn_games_registry_init(&app.games);

    gtk_argv[gtk_argc++] = argv[0];
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            kn_usage(argv[0]);
            return 0;
        } else if (strcmp(argv[i], "--windowed") == 0) {
            app.windowed = true;
        } else if (strcmp(argv[i], "--data-dir") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "--data-dir requires a path\n");
                kn_usage(argv[0]);
                return 2;
            }
            data_dir = argv[++i];
        } else if (strncmp(argv[i], "--data-dir=", 11) == 0) {
            data_dir = argv[i] + 11;
        } else if (strcmp(argv[i], "--content-dir") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "--content-dir requires a path\n");
                kn_usage(argv[0]);
                return 2;
            }
            content_dir = argv[++i];
        } else if (strncmp(argv[i], "--content-dir=", 14) == 0) {
            content_dir = argv[i] + 14;
        } else {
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
        fprintf(stderr, "Warning: %s\n", err.message);
        kn_content_store_free(&app.content);
        kn_content_store_init(&app.content);
        (void)kn_snprintf(app.content.warning, sizeof(app.content.warning), "%s", err.message);
    }

    {
        int status = kn_ui_run(gtk_argc, gtk_argv, &app);
        kn_db_close(&app.db);
        kn_content_store_free(&app.content);
        return status;
    }
}
