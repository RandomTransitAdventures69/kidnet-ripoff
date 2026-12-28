#ifndef KIDNET_GAMES_H
#define KIDNET_GAMES_H

#include <stddef.h>

typedef struct {
    const char *id;
    const char *name;
    const char *description;
} KnGame;

typedef struct {
    const KnGame *items[16];
    size_t count;
} KnGameList;

void kn_games_list(KnGameList *out);

#endif
