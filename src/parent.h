#ifndef KIDNET_PARENT_H
#define KIDNET_PARENT_H

#include <stdbool.h>
#include <stddef.h>

#include "db.h"
#include "util.h"

typedef struct {
    char profile_id[KN_MAX_ID];
    bool enabled;
    int daily_limit_minutes; /* -1 for unlimited */
    char updated_at[32];
} KnScreenTimePolicy;

typedef struct {
    char profile_id[KN_MAX_ID];
    char event_type[64];
    int duration_seconds;
    char occurred_at[32];
} KnActivityEvent;

typedef struct {
    KnActivityEvent items[128];
    size_t count;
} KnActivityList;

typedef struct {
    bool allowed;
    int used_seconds;
    int limit_seconds; /* -1 for unlimited */
    int remaining_seconds; /* -1 for unlimited */
} KnScreenTimeStatus;

bool kn_parent_set_policy(KnDb *db, const char *profile_id, bool enabled, int daily_limit_minutes, KnScreenTimePolicy *out, KnError *err);
bool kn_parent_get_policy(KnDb *db, const char *profile_id, KnScreenTimePolicy *out, KnError *err);
bool kn_parent_record_activity(KnDb *db, const char *profile_id, const char *event_type, int duration_seconds, KnError *err);
bool kn_parent_list_activity(KnDb *db, const char *profile_id, size_t limit, KnActivityList *out, KnError *err);
bool kn_parent_status_today(KnDb *db, const char *profile_id, KnScreenTimeStatus *out, KnError *err);

#endif
