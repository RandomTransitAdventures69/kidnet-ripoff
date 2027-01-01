#include "audio.h"

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static pid_t kn_audio_pid = -1;

static bool kn_which(const char *name, char *out, size_t out_size) {
    static const char *dirs[] = {
        "/usr/bin", "/usr/local/bin", "/opt/homebrew/bin", "/bin", "/usr/sbin"
    };
    size_t i;
    for (i = 0U; i < sizeof(dirs) / sizeof(dirs[0]); i++) {
        char path[KN_MAX_PATH];
        struct stat st;
        if (!kn_path_join(path, sizeof(path), dirs[i], name)) {
            continue;
        }
        if (stat(path, &st) == 0 && S_ISREG(st.st_mode) && access(path, X_OK) == 0) {
            (void)kn_snprintf(out, out_size, "%s", path);
            return true;
        }
    }
    return false;
}

void kn_audio_stop(void) {
    if (kn_audio_pid > 0) {
        int i;
        bool reaped = false;
        (void)kill(kn_audio_pid, SIGTERM);
        for (i = 0; i < 25; i++) {
            struct timespec ts;
            if (waitpid(kn_audio_pid, NULL, WNOHANG) == kn_audio_pid) {
                reaped = true;
                break;
            }
            ts.tv_sec = 0;
            ts.tv_nsec = 20000000L; /* 20 ms */
            (void)nanosleep(&ts, NULL);
        }
        if (!reaped) {
            (void)kill(kn_audio_pid, SIGKILL);
            while (waitpid(kn_audio_pid, NULL, 0) < 0) {
                if (errno != EINTR) break;
            }
        }
        kn_audio_pid = -1;
    }
}

bool kn_audio_is_playing(void) {
    if (kn_audio_pid <= 0) {
        return false;
    }
    if (waitpid(kn_audio_pid, NULL, WNOHANG) == kn_audio_pid) {
        kn_audio_pid = -1;
        return false;
    }
    return true;
}

bool kn_audio_play(const char *file_path, bool enabled, KnError *err) {
    char player[KN_MAX_PATH];
    struct stat st;
    pid_t pid;

    if (!enabled) {
        kn_error_set(err, "Audio is disabled. Enable audio in Settings and press Save first.");
        return false;
    }
    if (file_path == NULL || file_path[0] == '\0') {
        kn_error_set(err, "Choose a local audio file first.");
        return false;
    }
    if (stat(file_path, &st) != 0 || !S_ISREG(st.st_mode)) {
        kn_error_setf(err, "Audio file not found", file_path);
        return false;
    }

    kn_audio_stop();

    if (kn_which("afplay", player, sizeof(player))) {
        pid = fork();
        if (pid < 0) {
            kn_error_set(err, "Unable to start audio process");
            return false;
        }
        if (pid == 0) {
            execl(player, "afplay", file_path, (char *)NULL);
            _exit(127);
        }
    } else if (kn_which("paplay", player, sizeof(player))) {
        pid = fork();
        if (pid < 0) {
            kn_error_set(err, "Unable to start audio process");
            return false;
        }
        if (pid == 0) {
            execl(player, "paplay", file_path, (char *)NULL);
            _exit(127);
        }
    } else if (kn_which("aplay", player, sizeof(player))) {
        pid = fork();
        if (pid < 0) {
            kn_error_set(err, "Unable to start audio process");
            return false;
        }
        if (pid == 0) {
            execl(player, "aplay", file_path, (char *)NULL);
            _exit(127);
        }
    } else {
        kn_error_set(err, "No supported audio player found (install paplay or alsa-utils, or use macOS afplay).");
        return false;
    }

    kn_audio_pid = pid;
    kn_error_clear(err);
    return true;
}
