#include "games.h"

#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

void kn_games_registry_init(KnGameRegistry *registry) {
    if (registry == NULL) return;
    memset(registry, 0, sizeof(*registry));
}

static ssize_t kn_find_entry(const KnGameRegistry *registry, const char *game_id) {
    size_t i;
    if (registry == NULL || game_id == NULL) return -1;
    for (i = 0U; i < registry->count; i++) {
        if (strcmp(registry->entries[i].metadata.id, game_id) == 0) {
            return (ssize_t)i;
        }
    }
    return -1;
}

bool kn_games_register(KnGameRegistry *registry, const KnGameMetadata *metadata,
                       const KnGameLauncher *launcher, KnError *err) {
    KnGameMetadata clean;
    if (registry == NULL || metadata == NULL) {
        kn_error_set(err, "Invalid game metadata");
        return false;
    }
    memset(&clean, 0, sizeof(clean));
    if (kn_snprintf(clean.id, sizeof(clean.id), "%s", metadata->id) < 0 ||
        kn_snprintf(clean.name, sizeof(clean.name), "%s", metadata->name) < 0 ||
        kn_snprintf(clean.description, sizeof(clean.description), "%s", metadata->description) < 0 ||
        kn_snprintf(clean.version, sizeof(clean.version), "%s", metadata->version[0] != '\0' ? metadata->version : "1") < 0) {
        kn_error_set(err, "Game metadata field is too long");
        return false;
    }
    kn_trim(clean.id);
    kn_trim(clean.name);
    if (clean.id[0] == '\0' || clean.name[0] == '\0') {
        kn_error_set(err, "Game id and name cannot be empty");
        return false;
    }
    if (kn_find_entry(registry, clean.id) >= 0) {
        kn_error_setf(err, "Game is already registered", clean.id);
        return false;
    }
    if (registry->count >= KN_MAX_GAMES) {
        kn_error_set(err, "Game registry is full");
        return false;
    }
    registry->entries[registry->count].metadata = clean;
    if (launcher != NULL) {
        registry->entries[registry->count].launcher = *launcher;
        registry->entries[registry->count].has_launcher = true;
    } else {
        memset(&registry->entries[registry->count].launcher, 0, sizeof(KnGameLauncher));
        registry->entries[registry->count].has_launcher = false;
    }
    registry->count++;
    kn_error_clear(err);
    return true;
}

bool kn_games_get(const KnGameRegistry *registry, const char *game_id, KnGameMetadata *out, KnError *err) {
    ssize_t idx = kn_find_entry(registry, game_id);
    if (idx < 0 || out == NULL) {
        kn_error_setf(err, "Game not registered", game_id != NULL ? game_id : "");
        return false;
    }
    *out = registry->entries[idx].metadata;
    kn_error_clear(err);
    return true;
}

size_t kn_games_list(const KnGameRegistry *registry, KnGameMetadata *out, size_t max_items) {
    size_t n;
    size_t i;
    if (registry == NULL) return 0U;
    n = registry->count < max_items ? registry->count : max_items;
    if (out == NULL || n == 0U) return registry->count;
    /* Sort indices so the registry's internal insertion order stays unchanged. */
    {
        size_t order[KN_MAX_GAMES];
        for (i = 0U; i < registry->count; i++) order[i] = i;
        for (i = 1U; i < registry->count; i++) {
            size_t key = order[i];
            size_t j = i;
            while (j > 0U && strcmp(registry->entries[order[j - 1U]].metadata.id, registry->entries[key].metadata.id) > 0) {
                order[j] = order[j - 1U];
                j--;
            }
            order[j] = key;
        }
        for (i = 0U; i < n; i++) out[i] = registry->entries[order[i]].metadata;
    }
    return registry->count;
}

bool kn_games_get_launcher(const KnGameRegistry *registry, const char *game_id,
                           KnGameLauncher *out_launcher, KnError *err) {
    ssize_t idx = kn_find_entry(registry, game_id);
    if (idx < 0) {
        kn_error_setf(err, "Game not registered", game_id != NULL ? game_id : "");
        return false;
    }
    if (!registry->entries[idx].has_launcher || registry->entries[idx].launcher.launch == NULL) {
        kn_error_setf(err, "No game implementation is registered for", game_id);
        return false;
    }
    if (out_launcher != NULL) {
        *out_launcher = registry->entries[idx].launcher;
    }
    kn_error_clear(err);
    return true;
}

void kn_game_manager_init(KnGameManager *manager, KnGameRegistry *registry) {
    if (manager == NULL) return;
    memset(manager, 0, sizeof(*manager));
    manager->registry = registry;
}

static ssize_t kn_find_running(const KnGameManager *manager, const char *game_id) {
    size_t i;
    for (i = 0U; i < manager->running_count; i++) {
        if (strcmp(manager->running[i].game_id, game_id) == 0) {
            return (ssize_t)i;
        }
    }
    return -1;
}

bool kn_game_manager_launch(KnGameManager *manager, const char *game_id, KnError *err) {
    KnGameLauncher launcher;
    KnGameSession session;
    if (manager == NULL || manager->registry == NULL || game_id == NULL) {
        kn_error_set(err, "Game manager is not initialized");
        return false;
    }
    if (kn_find_running(manager, game_id) >= 0) {
        kn_error_setf(err, "Game is already running", game_id);
        return false;
    }
    if (!kn_games_get_launcher(manager->registry, game_id, &launcher, err)) {
        return false;
    }
    memset(&session, 0, sizeof(session));
    if (!launcher.launch(launcher.ctx, &session, err)) {
        return false;
    }
    if (manager->running_count >= KN_MAX_GAMES) {
        if (session.close_session != NULL) session.close_session(session.ctx);
        kn_error_set(err, "Too many running games");
        return false;
    }
    (void)kn_snprintf(manager->running[manager->running_count].game_id,
                      sizeof(manager->running[manager->running_count].game_id), "%s", game_id);
    manager->running[manager->running_count].session = session;
    manager->running_count++;
    kn_error_clear(err);
    return true;
}

bool kn_game_manager_close(KnGameManager *manager, const char *game_id, KnError *err) {
    ssize_t idx;
    size_t i;
    if (manager == NULL || game_id == NULL) {
        kn_error_set(err, "Game manager is not initialized");
        return false;
    }
    idx = kn_find_running(manager, game_id);
    if (idx < 0) {
        kn_error_setf(err, "Game is not running", game_id);
        return false;
    }
    if (manager->running[idx].session.close_session != NULL) {
        manager->running[idx].session.close_session(manager->running[idx].session.ctx);
    }
    for (i = (size_t)idx; i + 1U < manager->running_count; i++) {
        manager->running[i] = manager->running[i + 1U];
    }
    manager->running_count--;
    memset(&manager->running[manager->running_count], 0, sizeof(KnRunningGame));
    kn_error_clear(err);
    return true;
}

void kn_game_manager_shutdown(KnGameManager *manager) {
    if (manager == NULL) return;
    while (manager->running_count > 0U) {
        KnRunningGame *last = &manager->running[manager->running_count - 1U];
        if (last->session.close_session != NULL) {
            last->session.close_session(last->session.ctx);
        }
        manager->running_count--;
    }
    memset(manager->running, 0, sizeof(manager->running));
}

static int kn_cmp_str_id(const void *a, const void *b) {
    return strcmp((const char *)a, (const char *)b);
}

size_t kn_game_manager_running(const KnGameManager *manager, char ids[][KN_MAX_ID], size_t max_ids) {
    size_t n;
    size_t i;
    if (manager == NULL || manager->running_count == 0U) return 0U;
    n = manager->running_count < max_ids ? manager->running_count : max_ids;
    if (ids != NULL) {
        for (i = 0U; i < n; i++) {
            (void)kn_snprintf(ids[i], KN_MAX_ID, "%s", manager->running[i].game_id);
        }
        qsort(ids, n, sizeof(ids[0]), kn_cmp_str_id);
    }
    return manager->running_count;
}
