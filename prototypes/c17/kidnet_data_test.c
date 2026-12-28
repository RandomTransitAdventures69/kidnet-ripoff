#define _POSIX_C_SOURCE 200809L
#include "kidnet_data.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    char temporary[] = "/tmp/kidnet-c-test-XXXXXX";
    char active_id[64];
    char setting[128];
    char profile_value[64];
    char db_path[1200];
    char settings_path[1200];
    char *data_dir;
    KnApp app;
    KnProfile profiles[KN_MAX_PROFILES];
    KnProfile learner;
    KnProfile second_learner;
    KnLessonContent content;
    KnScreenTimePolicy policy = {true, true, 45, 0};
    KnActivityEvent activity[4];
    char completed[KN_MAX_LESSONS][96];
    size_t profile_count;
    size_t completed_count;
    size_t activity_count;
    size_t i;
    unsigned attempts;
    unsigned best;
    unsigned maximum;
    int temp_fd;

    assert(argc == 2);
    temp_fd = mkstemp(temporary);
    assert(temp_fd >= 0);
    assert(close(temp_fd) == 0);
    assert(unlink(temporary) == 0);
    assert(mkdir(temporary, 0700) == 0);
    data_dir = temporary;
    if (!kn_app_open(&app, data_dir, argv[1])) {
        (void)fprintf(stderr, "open failure: %s\n", app.error);
        return 1;
    }
    assert(app.lesson_count == 9);
    for (i = 0; i < app.lesson_count; i++) {
        assert(kn_load_lesson(&app, &app.lessons[i], &content));
        assert(content.question_count == app.lessons[i].question_count);
        assert(content.question_count > 0);
    }

    assert(kn_create_profile(&app, "C Learner", "Grade 2", &learner));
    assert(strcmp(learner.name, "C Learner") == 0);
    assert(!kn_create_profile(&app, "  ", "Grade 2", &second_learner));
    (void)snprintf(learner.name, sizeof(learner.name), "  Updated Learner  ");
    assert(kn_update_profile(&app, &learner));
    assert(kn_create_profile(&app, "Second Learner", "Grade 5", &second_learner));
    assert(kn_delete_profile(&app, second_learner.id));
    (void)snprintf(learner.name, sizeof(learner.name), "C Learner");
    assert(kn_update_profile(&app, &learner));
    assert(kn_set_active_profile(&app, learner.id));
    assert(kn_get_active_profile(&app, active_id));
    assert(strcmp(active_id, learner.id) == 0);
    assert(kn_set_system_setting(&app, "audio_enabled", "false"));
    assert(kn_set_system_setting(&app, "music_file", "\"/tmp/school music.wav\""));
    assert(kn_get_system_setting(&app, "music_file", setting, sizeof(setting)));
    assert(strcmp(setting, "\"/tmp/school music.wav\"") == 0);
    assert(kn_set_profile_setting(&app, learner.id, "large_text", "true"));
    assert(kn_get_profile_setting(&app, learner.id, "large_text",
                                  profile_value, sizeof(profile_value)));
    assert(strcmp(profile_value, "true") == 0);

    assert(kn_record_attempt(&app, learner.id, app.lessons[0].id, 1, 2));
    assert(kn_attempt_summary(&app, learner.id, app.lessons[0].id,
                              &attempts, &best, &maximum));
    assert(attempts == 1 && best == 1 && maximum == 2);
    assert(kn_completed_lessons(&app, learner.id, completed, &completed_count));
    assert(completed_count == 1);
    assert(strcmp(completed[0], app.lessons[0].id) == 0);

    assert(kn_set_policy(&app, learner.id, &policy));
    assert(kn_record_activity(&app, learner.id, "lesson_completed", 120));
    assert(kn_get_policy(&app, learner.id, &policy));
    assert(policy.enabled && policy.daily_limit_minutes == 45);
    assert(policy.used_today_seconds == 120);
    assert(kn_list_activity(&app, learner.id, activity, 4, &activity_count));
    assert(activity_count == 1);
    assert(strcmp(activity[0].event_type, "lesson_completed") == 0);

    kn_app_close(&app);
    assert(kn_app_open(&app, data_dir, argv[1]));
    assert(kn_list_profiles(&app, profiles, KN_MAX_PROFILES, &profile_count));
    assert(profile_count == 1);
    assert(strcmp(profiles[0].id, learner.id) == 0);
    assert(kn_get_active_profile(&app, active_id));
    assert(strcmp(active_id, learner.id) == 0);
    assert(kn_attempt_summary(&app, learner.id, app.lessons[0].id,
                              &attempts, &best, &maximum));
    assert(attempts == 1);
    kn_app_close(&app);

    (void)snprintf(db_path, sizeof(db_path), "%s/data.sqlite3", data_dir);
    (void)snprintf(settings_path, sizeof(settings_path), "%s/settings.json", data_dir);
    assert(remove(db_path) == 0);
    assert(remove(settings_path) == 0);
    assert(rmdir(data_dir) == 0);
    puts("C data tests passed.");
    return 0;
}
