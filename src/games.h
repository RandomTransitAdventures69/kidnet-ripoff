#ifndef KIDNET_GAMES_H
#define KIDNET_GAMES_H

#include <stdbool.h>
#include <stddef.h>

#include "util.h"

#define KN_MAX_GAMES 64

typedef struct {
    char id[KN_MAX_ID];
    char name[KN_MAX_NAME];
    char description[KN_MAX_TEXT];
    char version[32];
} KnGameMetadata;

typedef struct {
    void (*close_session)(void *ctx);
    void *ctx;
} KnGameSession;

typedef struct {
    bool (*launch)(void *ctx, KnGameSession *out_session, KnError *err);
    void *ctx;
} KnGameLauncher;

typedef struct {
    KnGameMetadata metadata;
    KnGameLauncher launcher;
    bool has_launcher;
} KnGameEntry;

typedef struct {
    KnGameEntry entries[KN_MAX_GAMES];
    size_t count;
} KnGameRegistry;

typedef struct {
    char game_id[KN_MAX_ID];
    KnGameSession session;
} KnRunningGame;

typedef struct {
    KnGameRegistry *registry;
    KnRunningGame running[KN_MAX_GAMES];
    size_t running_count;
} KnGameManager;

void kn_games_registry_init(KnGameRegistry *registry);
bool kn_games_register(KnGameRegistry *registry, const KnGameMetadata *metadata,
                       const KnGameLauncher *launcher, KnError *err);
bool kn_games_get(const KnGameRegistry *registry, const char *game_id, KnGameMetadata *out, KnError *err);
/* Returns total registered game count; fills up to max_items sorted by id. */
size_t kn_games_list(const KnGameRegistry *registry, KnGameMetadata *out, size_t max_items);
bool kn_games_get_launcher(const KnGameRegistry *registry, const char *game_id,
                           KnGameLauncher *out_launcher, KnError *err);

void kn_game_manager_init(KnGameManager *manager, KnGameRegistry *registry);
/* Calls close_session on any still-running games and resets tracking. */
void kn_game_manager_shutdown(KnGameManager *manager);
bool kn_game_manager_launch(KnGameManager *manager, const char *game_id, KnError *err);
bool kn_game_manager_close(KnGameManager *manager, const char *game_id, KnError *err);
/* Returns total running game count; fills up to max_ids sorted ids. */
size_t kn_game_manager_running(const KnGameManager *manager, char ids[][KN_MAX_ID], size_t max_ids);

#endif
