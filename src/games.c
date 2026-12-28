#include "games.h"

void kn_games_list(KnGameList *out) {
    if (out == NULL) {
        return;
    }
    /* No game implementations are bundled. The registry is intentionally empty
     * but the UI shows a real, honest state instead of fake playable games. */
    out->count = 0U;
}
