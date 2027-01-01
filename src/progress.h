#ifndef KIDNET_PROGRESS_H
#define KIDNET_PROGRESS_H

#include <stdbool.h>
#include <stddef.h>

#include "db.h"
#include "util.h"

typedef struct {
    int64_t id;
    char profile_id[KN_MAX_ID];
    char lesson_id[KN_MAX_ID];
    double score;
    double max_score;
    bool completed;
    char attempted_at[32];
} KnAttempt;

typedef struct {
    KnAttempt items[256];
    size_t count;
} KnAttemptList;

bool kn_progress_record(KnDb *db, const char *profile_id, const char *lesson_id, double score, double max_score,
                        bool completed, KnAttempt *out, KnError *err);
bool kn_progress_list(KnDb *db, const char *profile_id, const char *lesson_id, KnAttemptList *out, KnError *err);
/* out_count receives the total number of distinct completed lessons; up to
 * max_ids lesson ids are copied into ids (which may be NULL when max_ids == 0). */
bool kn_progress_completed(KnDb *db, const char *profile_id, char ids[][KN_MAX_ID], size_t max_ids,
                           size_t *out_count, KnError *err);
bool kn_progress_is_completed(KnDb *db, const char *profile_id, const char *lesson_id, bool *out_completed, KnError *err);

#endif
