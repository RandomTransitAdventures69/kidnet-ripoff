#ifdef NDEBUG
#undef NDEBUG
#endif

#include <assert.h>
#include <limits.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "../src/audio.h"
#include "../src/content.h"
#include "../src/db.h"
#include "../src/games.h"
#include "../src/net.h"
#include "../src/parent.h"
#include "../src/profile.h"
#include "../src/progress.h"
#include "../src/settings.h"
#include "../src/util.h"

static void make_temp_dir(char *out, size_t out_size) {
    static int counter = 0;
    char tmpl[256];
    counter++;
    (void)kn_snprintf(tmpl, sizeof(tmpl), "/tmp/kidnet-test-%ld-%d", (long)getpid(), counter);
    assert(mkdir(tmpl, 0700) == 0);
    (void)kn_snprintf(out, out_size, "%s", tmpl);
}

static void write_text_file(const char *path, const char *text) {
    assert(kn_file_write_all(path, text, NULL));
}

static void remove_file_if_present(const char *path) {
    if (remove(path) != 0) {
        /* Ignore already-removed files. */
    }
}

static void cleanup_dir3(const char *dir, const char *f1, const char *f2, const char *f3) {
    char p[512];
    if (f1 != NULL) {
        (void)kn_snprintf(p, sizeof(p), "%s/%s", dir, f1);
        remove_file_if_present(p);
    }
    if (f2 != NULL) {
        (void)kn_snprintf(p, sizeof(p), "%s/%s", dir, f2);
        remove_file_if_present(p);
    }
    if (f3 != NULL) {
        (void)kn_snprintf(p, sizeof(p), "%s/%s", dir, f3);
        remove_file_if_present(p);
    }
    assert(rmdir(dir) == 0);
}

static void test_util(void) {
    char buf[64];
    char small[8];
    char id[40];
    char path[256];
    KnError err;
    const char *p;
    char decoded[64];

    assert(kn_uuid4(id, sizeof(id)) != NULL);
    assert(strlen(id) == 36);
    assert(id[8] == '-' && id[13] == '-' && id[18] == '-' && id[23] == '-');
    assert(id[14] == '4');

    assert(kn_utc_now(buf, sizeof(buf)) != NULL);
    assert(strlen(buf) == 25);
    assert(strcmp(buf + 19, "+00:00") == 0);
    assert(buf[4] == '-' && buf[7] == '-' && buf[10] == 'T' && buf[13] == ':' && buf[16] == ':');
    assert(kn_utc_now_epoch() > 1700000000);

    assert(kn_snprintf(buf, sizeof(buf), "%s-%d", "abc", 7) == 5);
    assert(strcmp(buf, "abc-7") == 0);
    assert(kn_snprintf(small, sizeof(small), "%s", "this string is too long") == -1);
    assert(small[sizeof(small) - 1U] == '\0');

    strcpy(buf, "  hello world \n");
    kn_trim(buf);
    assert(strcmp(buf, "hello world") == 0);
    strcpy(buf, "   \t\n");
    kn_trim(buf);
    assert(buf[0] == '\0');

    assert(kn_path_join(path, sizeof(path), "/tmp", "kidnet-test"));
    assert(strcmp(path, "/tmp/kidnet-test") == 0);
    assert(!kn_path_join(NULL, 0U, "/tmp", "kidnet-test"));
    assert(!kn_path_join(path, 0U, "/tmp", "kidnet-test"));
    assert(!kn_path_join(path, sizeof(path), NULL, "kidnet-test"));
    assert(path[0] == '\0');

    /* JSON string escapes and surrogate pairs. */
    p = "\"a\\\"b\\\\c\\/d\\n\\t\\u0041\\u00e9\\uD83D\\uDE00\"";
    assert(kn_json_parse_string(&p, decoded, sizeof(decoded), &err));
    assert(strcmp(decoded, "a\"b\\c/d\n\tA\xc3\xa9\xf0\x9f\x98\x80") == 0);
    assert(*p == '\0');

    p = "\"\\uD800\"";
    assert(!kn_json_parse_string(&p, decoded, sizeof(decoded), &err));
    p = "\"\\uDC00\"";
    assert(!kn_json_parse_string(&p, decoded, sizeof(decoded), &err));
    p = "\"\\uD800\\u0041\"";
    assert(!kn_json_parse_string(&p, decoded, sizeof(decoded), &err));
    p = "\"\\uD800\\u";
    assert(!kn_json_parse_string(&p, decoded, sizeof(decoded), &err));
    p = "\"\\uD8";
    assert(!kn_json_parse_string(&p, decoded, sizeof(decoded), &err));
    p = "\"\\u0000\"";
    assert(!kn_json_parse_string(&p, decoded, sizeof(decoded), &err));
    p = "\"\\q\"";
    assert(!kn_json_parse_string(&p, decoded, sizeof(decoded), &err));
    p = "\"line\nbreak\"";
    assert(!kn_json_parse_string(&p, decoded, sizeof(decoded), &err));
    p = "\"unterminated";
    assert(!kn_json_parse_string(&p, decoded, sizeof(decoded), &err));
    p = "\"too long for small buffer\"";
    assert(!kn_json_parse_string(&p, small, sizeof(small), &err));
    /* Skipping a string with out == NULL has no small-buffer limit. */
    p = "\"this is a very long string value that exceeds eight bytes\"";
    assert(kn_json_parse_string(&p, NULL, 0U, &err));

    assert(kn_json_validate("{\"a\":[1, -2.5e+3, true, false, null, \"x\"], \"b\":{}}", &err));
    assert(kn_json_validate("\"hello\"", &err));
    assert(!kn_json_validate("{\"a\":1,}", &err));
    assert(!kn_json_validate("[1,]", &err));
    assert(!kn_json_validate("01", &err));
    assert(!kn_json_validate("+1", &err));
    assert(!kn_json_validate(".5", &err));
    assert(!kn_json_validate("1.", &err));
    assert(!kn_json_validate("NaN", &err));
    assert(!kn_json_validate("{'a':1}", &err));
    assert(!kn_json_validate("{} trailing", &err));
    assert(!kn_json_validate("\"unclosed", &err));

    kn_error_clear(&err);
    assert(err.ok);
}

static void test_db_profile_progress(void) {
    char dir[256];
    char dbpath[300];
    KnDb db;
    KnError err;
    KnProfile p1, p2, got, updated;
    KnProfileList list;
    KnAttempt attempt;
    KnAttemptList attempts;
    char completed[16][KN_MAX_ID];
    size_t completed_count = 0U;
    bool done = false;

    make_temp_dir(dir, sizeof(dir));
    (void)kn_snprintf(dbpath, sizeof(dbpath), "%s/test.sqlite3", dir);
    assert(kn_db_open(&db, dbpath, &err));
    assert(kn_db_init(&db, &err));

    assert(kn_profile_create(&db, "  Ada  ", "Grade 1", "{\"theme\":\"sky\"}", &p1, &err));
    assert(strcmp(p1.name, "Ada") == 0);
    assert(strlen(p1.created_at) == 25);
    assert(!kn_profile_create(&db, "   ", "Grade 1", NULL, &p2, &err));
    assert(!kn_profile_create(&db, "Kid", "Grade 99", NULL, &p2, &err));
    assert(!kn_profile_create(&db, "Kid", "VPK", "[1,2]", &p2, &err));
    assert(!kn_profile_create(&db, "Kid", "VPK", "{broken", &p2, &err));

    assert(kn_profile_create(&db, "Ben", "VPK", NULL, &p2, &err));
    assert(strcmp(p2.preferences_json, "{}") == 0);
    assert(kn_profile_list(&db, &list, &err));
    assert(list.count == 2);
    assert(strcmp(list.items[0].name, "Ada") == 0);
    assert(strcmp(list.items[1].name, "Ben") == 0);

    /* NULL prefs on update preserve existing preferences. */
    assert(kn_profile_update(&db, p1.id, "Ada Lovelace", "Grade 2", NULL, &updated, &err));
    assert(strcmp(updated.name, "Ada Lovelace") == 0);
    assert(strcmp(updated.grade_band, "Grade 2") == 0);
    assert(strcmp(updated.preferences_json, "{\"theme\":\"sky\"}") == 0);

    assert(kn_progress_record(&db, p1.id, "lesson-1", 1.0, 3.0, false, &attempt, &err));
    assert(!kn_progress_is_completed(&db, p1.id, "lesson-1", &done, &err) || !done);
    assert(kn_progress_is_completed(&db, p1.id, "lesson-1", &done, &err));
    assert(done == false);
    assert(!kn_progress_record(&db, p1.id, "lesson-1", 5.0, 3.0, true, &attempt, &err));
    assert(!kn_progress_record(&db, p1.id, "   ", 1.0, 3.0, true, &attempt, &err));
    assert(!kn_progress_record(&db, "nonexistent", "l1", 1.0, 3.0, true, &attempt, &err));

    assert(kn_progress_record(&db, p1.id, "lesson-1", 3.0, 3.0, true, &attempt, &err));
    assert(kn_progress_record(&db, p1.id, "lesson-2", 4.0, 5.0, true, &attempt, &err));
    assert(kn_progress_record(&db, p1.id, "lesson-1", 2.0, 3.0, true, &attempt, &err));
    assert(kn_progress_list(&db, p1.id, "lesson-1", &attempts, &err));
    assert(attempts.count == 3);
    assert(kn_progress_list(&db, p1.id, NULL, &attempts, &err));
    assert(attempts.count == 4);

    assert(kn_progress_completed(&db, p1.id, NULL, 0U, &completed_count, &err));
    assert(completed_count == 2);
    assert(kn_progress_completed(&db, p1.id, completed, 1U, &completed_count, &err));
    assert(completed_count == 2);
    assert(strcmp(completed[0], "lesson-1") == 0);
    assert(kn_progress_completed(&db, p1.id, completed, 16U, &completed_count, &err));
    assert(completed_count == 2);
    assert(kn_progress_is_completed(&db, p1.id, "lesson-1", &done, &err) && done);
    assert(kn_progress_is_completed(&db, p1.id, "lesson-3", &done, &err) && !done);

    assert(kn_progress_record(&db, p1.id, "  lesson-3 \t", 1.0, 1.0, true, &attempt, &err));
    assert(strcmp(attempt.lesson_id, "lesson-3") == 0);
    assert(kn_progress_list(&db, p1.id, "lesson-3", &attempts, &err));
    assert(attempts.count == 1U);

    assert(kn_profile_get(&db, p1.id, &got, &err));
    assert(kn_profile_delete(&db, p1.id, &err));
    assert(!kn_profile_get(&db, p1.id, &p1, &err));

    kn_db_close(&db);
    {
        char wal[320];
        char shm[320];
        (void)kn_snprintf(wal, sizeof(wal), "%s-wal", dbpath);
        (void)kn_snprintf(shm, sizeof(shm), "%s-shm", dbpath);
        remove_file_if_present(wal);
        remove_file_if_present(shm);
    }
    cleanup_dir3(dir, "test.sqlite3", NULL, NULL);
}

static void test_settings_and_parent(void) {
    char dir[256];
    char dbpath[300];
    char settings_path[300];
    KnDb db;
    KnError err;
    KnSettings s;
    KnSettings loaded;
    KnProfile p;
    bool large = false;
    KnScreenTimePolicy policy;
    KnScreenTimeStatus status;
    KnActivityList activity;
    char *raw = NULL;

    make_temp_dir(dir, sizeof(dir));
    (void)kn_snprintf(dbpath, sizeof(dbpath), "%s/test.sqlite3", dir);
    (void)kn_snprintf(settings_path, sizeof(settings_path), "%s/settings.json", dir);

    assert(kn_db_open(&db, dbpath, &err));
    assert(kn_db_init(&db, &err));
    assert(kn_profile_create(&db, "Sam", "VPK", NULL, &p, &err));

    /* Defaults: audio disabled by default, missing settings file non-fatal. */
    kn_settings_default(&s);
    assert(s.audio_enabled == false);
    assert(kn_settings_load(settings_path, &loaded, &err));
    assert(loaded.audio_enabled == false);
    assert(loaded.active_profile_id[0] == '\0');

    s.large_text = true;
    s.audio_enabled = true;
    s.reduce_motion = true;
    (void)kn_snprintf(s.music_file, sizeof(s.music_file), "%s", "/tmp/a\"b\\c.mp3");
    (void)kn_snprintf(s.active_profile_id, sizeof(s.active_profile_id), "%s", p.id);
    assert(kn_settings_save(settings_path, &s, &err));
    assert(kn_settings_load(settings_path, &loaded, &err));
    assert(loaded.large_text == true);
    assert(loaded.audio_enabled == true);
    assert(loaded.reduce_motion == true);
    assert(strcmp(loaded.music_file, "/tmp/a\"b\\c.mp3") == 0);
    assert(strcmp(loaded.active_profile_id, p.id) == 0);

    /* Clearing active profile writes JSON null; unknown top-level keys preserved. */
    write_text_file(settings_path,
                    "{\n"
                    "  \"audio_enabled\": false,\n"
                    "  \"active_profile_id\": null,\n"
                    "  \"custom_plugin\": { \"enabled\": true, \"values\": [1, 2, \"three\"] }\n"
                    "}\n");
    assert(kn_settings_load(settings_path, &loaded, &err));
    assert(loaded.active_profile_id[0] == '\0');
    loaded.large_text = true;
    assert(kn_settings_save(settings_path, &loaded, &err));
    assert(kn_file_read_all(settings_path, &raw, NULL, &err));
    assert(strstr(raw, "\"active_profile_id\": null") != NULL);
    assert(strstr(raw, "\"custom_plugin\"") != NULL);
    assert(strstr(raw, "[1, 2, \"three\"]") != NULL);
    assert(kn_json_validate(raw, &err));
    free(raw);
    assert(kn_settings_load(settings_path, &loaded, &err));
    assert(loaded.large_text == true);

    write_text_file(settings_path, "[1, 2, 3]");
    assert(!kn_settings_load(settings_path, &loaded, &err));
    write_text_file(settings_path, "{\"audio_enabled\": tru}");
    assert(!kn_settings_load(settings_path, &loaded, &err));

    assert(kn_settings_profile_set_bool(&db, p.id, "large_text", false, &err));
    assert(kn_settings_profile_get_bool(&db, p.id, "large_text", true, &large, &err));
    assert(large == false);
    assert(!kn_settings_profile_set_bool(&db, "missing-profile", "large_text", true, &err));
    assert(!kn_settings_profile_get_bool(&db, "missing-profile", "large_text", false, &large, &err));

    /* Parent controls. */
    assert(kn_parent_get_policy(&db, p.id, &policy, &err));
    assert(policy.enabled == false && policy.daily_limit_minutes == -1);
    assert(!kn_parent_set_policy(&db, p.id, true, -2, &policy, &err));
    assert(!kn_parent_set_policy(&db, p.id, true, INT_MAX, &policy, &err));
    assert(kn_parent_set_policy(&db, p.id, true, 30, &policy, &err));
    assert(policy.enabled == true && policy.daily_limit_minutes == 30);

    assert(!kn_parent_record_activity(&db, p.id, "unknown_event", 0, &err));
    assert(!kn_parent_record_activity(&db, p.id, "lesson_started", -5, &err));
    assert(kn_parent_record_activity(&db, p.id, "lesson_started", 0, &err));
    assert(kn_parent_record_activity(&db, p.id, "lesson_completed", 120, &err));
    assert(kn_parent_record_activity(&db, p.id, "session_ended", 10, &err));

    /* Insert an event from yesterday directly to verify date-range filtering. */
    {
        char sql[512];
        time_t yesterday = time(NULL) - 86400;
        struct tm tmv;
        gmtime_r(&yesterday, &tmv);
        (void)snprintf(sql, sizeof(sql),
                       "INSERT INTO activity_events(profile_id,event_type,duration_seconds,occurred_at) "
                       "VALUES ('%s','lesson_completed',99999,'%04d-%02d-%02dT12:00:00+00:00')",
                       p.id, tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday);
        assert(kn_db_exec(&db, sql, &err));
    }

    assert(kn_parent_status_today(&db, p.id, &status, &err));
    assert(status.used_seconds == 130);
    assert(status.limit_seconds == 1800);
    assert(status.remaining_seconds == 1670);
    assert(status.allowed == true);

    assert(!kn_parent_list_activity(&db, p.id, 0U, &activity, &err));
    assert(kn_parent_list_activity(&db, p.id, 2U, &activity, &err));
    assert(activity.count == 2);
    assert(strcmp(activity.items[0].event_type, "session_ended") == 0);

    kn_parent_set_policy(&db, p.id, true, -1, &policy, &err);
    assert(policy.daily_limit_minutes == -1);
    assert(kn_parent_status_today(&db, p.id, &status, &err));
    assert(status.limit_seconds == -1 && status.remaining_seconds == -1 && status.allowed);

    kn_db_close(&db);
    cleanup_dir3(dir, "test.sqlite3", "settings.json", NULL);
}

static const char *VALID_TEMPLATE_JSON =
    "{"
    "\"schema_version\": 1,"
    "\"template_id\": \"demo_tpl\","
    "\"grade_band\": \"Grade 1\","
    "\"subject\": \"Science\","
    "\"title\": \"Plants \\u0026 Sun\","
    "\"lessons\": ["
    "  {"
    "    \"id\": \"l1\", \"title\": \"Leaves\", \"difficulty\": \"EASY\", \"metadata\": {\"mins\": 5},"
    "    \"questions\": ["
    "      {\"id\": \"q1\", \"prompt\": \"Color?\", \"answers\": [\" green \", \"Blue\"], \"correct_answer\": \"green\", \"explanation\": \"Leaves are green.\"},"
    "      {\"id\": \"q2\", \"prompt\": \"Light?\", \"answers\": [\"Yes\", \"No\"], \"correct_answer\": \"Yes\", \"explanation\": \"Plants need light.\"}"
    "    ]"
    "  },"
    "  {"
    "    \"id\": \"l2\", \"title\": \"Roots\", \"difficulty\": \"hard\","
    "    \"questions\": ["
    "      {\"id\": \"q1\", \"prompt\": \"Underground?\", \"answers\": [\"Yes\", \"No\"], \"correct_answer\": \"Yes\", \"explanation\": \"Roots grow below.\"}"
    "    ]"
    "  }"
    "]"
    "}";

static void expect_template_invalid(const char *json, const char *expected_id) {
    KnTemplate tpl;
    KnError err;
    assert(!kn_content_parse_json(json, expected_id, &tpl, &err));
    assert(!err.ok);
    assert(tpl.lessons == NULL);
    kn_content_template_free(&tpl);
}

static void test_content(void) {
    KnContentStore store;
    KnTemplate tpl;
    KnError err;
    const KnTemplate *found;
    const KnLesson *lesson;
    char dir[256];

    /* Minimal valid template: trimming, lowercased difficulty, unicode escape. */
    assert(kn_content_parse_json(VALID_TEMPLATE_JSON, "demo_tpl", &tpl, &err));
    assert(strcmp(tpl.template_id, "demo_tpl") == 0);
    assert(strcmp(tpl.title, "Plants & Sun") == 0);
    assert(tpl.lesson_count == 2);
    assert(strcmp(tpl.lessons[0].difficulty, "easy") == 0);
    assert(tpl.lessons[0].question_count == 2);
    assert(strcmp(tpl.lessons[0].questions[0].answers[0], "green") == 0);
    /* Same question id allowed in a different lesson. */
    assert(strcmp(tpl.lessons[1].questions[0].id, "q1") == 0);
    assert(kn_content_find_lesson(&tpl, "l2") != NULL);
    assert(kn_content_find_lesson(&tpl, "nope") == NULL);
    kn_content_template_free(&tpl);

    /* Invalid templates. */
    expect_template_invalid("[]", NULL);
    expect_template_invalid("{\"schema_version\":2,\"template_id\":\"a\",\"grade_band\":\"VPK\",\"subject\":\"s\",\"title\":\"t\",\"lessons\":[{\"id\":\"l\",\"title\":\"t\",\"difficulty\":\"easy\",\"questions\":[{\"id\":\"q\",\"prompt\":\"p\",\"answers\":[\"a\",\"b\"],\"correct_answer\":\"a\",\"explanation\":\"e\"}]}]}", NULL);
    expect_template_invalid("{\"schema_version\":true,\"template_id\":\"a\",\"grade_band\":\"VPK\",\"subject\":\"s\",\"title\":\"t\",\"lessons\":[]}", NULL);
    expect_template_invalid("{\"schema_version\":1.0,\"template_id\":\"a\",\"grade_band\":\"VPK\",\"subject\":\"s\",\"title\":\"t\",\"lessons\":[]}", NULL);
    expect_template_invalid("{\"schema_version\":1,\"template_id\":\"bad id\",\"grade_band\":\"VPK\",\"subject\":\"s\",\"title\":\"t\",\"lessons\":[{\"id\":\"l\",\"title\":\"t\",\"difficulty\":\"easy\",\"questions\":[{\"id\":\"q\",\"prompt\":\"p\",\"answers\":[\"a\",\"b\"],\"correct_answer\":\"a\",\"explanation\":\"e\"}]}]}", NULL);
    expect_template_invalid(VALID_TEMPLATE_JSON, "different_file_stem");

    /* Systematic field-mutation checks via string replacement on a known-good body. */
    {
        struct { const char *from; const char *to; } cases[] = {
            { "\"grade_band\": \"Grade 1\"", "\"grade_band\": \"College\"" },
            { "\"subject\": \"Science\"", "\"subject\": \"   \"" },
            { "\"difficulty\": \"EASY\"", "\"difficulty\": \"extreme\"" },
            { "\"metadata\": {\"mins\": 5}", "\"metadata\": [1, 2]" },
            { "\"answers\": [\" green \", \"Blue\"]", "\"answers\": [\"only-one\"]" },
            { "\"correct_answer\": \"green\"", "\"correct_answer\": \"red\"" },
            { "\"explanation\": \"Leaves are green.\"", "\"explanation\": \"\"" },
            { "\"id\": \"q2\"", "\"id\": \"q1\"" },
            { "\"id\": \"l2\"", "\"id\": \"l1\"" },
            { "\"schema_version\": 1", "\"schema_version\": \"1\"" }
        };
        size_t i;
        for (i = 0U; i < sizeof(cases) / sizeof(cases[0]); i++) {
            char mutated[8192];
            const char *at = strstr(VALID_TEMPLATE_JSON, cases[i].from);
            assert(at != NULL);
            {
                size_t head = (size_t)(at - VALID_TEMPLATE_JSON);
                size_t to_len = strlen(cases[i].to);
                memcpy(mutated, VALID_TEMPLATE_JSON, head);
                memcpy(mutated + head, cases[i].to, to_len);
                strcpy(mutated + head + to_len, at + strlen(cases[i].from));
            }
            expect_template_invalid(mutated, NULL);
        }
        /* Empty lessons array and empty questions array. */
        expect_template_invalid("{\"schema_version\":1,\"template_id\":\"a\",\"grade_band\":\"VPK\",\"subject\":\"s\",\"title\":\"t\",\"lessons\":[]}", NULL);
    }

    /* Load directory with valid, skipped, and ignored files; verify non-fatal skip. */
    make_temp_dir(dir, sizeof(dir));
    {
        char p[512];
        (void)kn_snprintf(p, sizeof(p), "%s/alpha.json", dir);
        write_text_file(p, "{\"schema_version\":1,\"template_id\":\"alpha\",\"grade_band\":\"VPK\",\"subject\":\"ABC\",\"title\":\"Alpha\",\"lessons\":[{\"id\":\"l\",\"title\":\"One\",\"difficulty\":\"medium\",\"questions\":[{\"id\":\"q\",\"prompt\":\"A?\",\"answers\":[\"A\",\"B\"],\"correct_answer\":\"A\",\"explanation\":\"Yes\"}]}]}");
        (void)kn_snprintf(p, sizeof(p), "%s/manifest.json", dir);
        write_text_file(p, "not json at all");
        (void)kn_snprintf(p, sizeof(p), "%s/.hidden.json", dir);
        write_text_file(p, "also not json");
        (void)kn_snprintf(p, sizeof(p), "%s/notes.txt", dir);
        write_text_file(p, "ignore me");
        (void)kn_snprintf(p, sizeof(p), "%s/mismatch.json", dir);
        write_text_file(p, "{\"schema_version\":1,\"template_id\":\"wrong\",\"grade_band\":\"VPK\",\"subject\":\"s\",\"title\":\"t\",\"lessons\":[{\"id\":\"l\",\"title\":\"t\",\"difficulty\":\"easy\",\"questions\":[{\"id\":\"q\",\"prompt\":\"p\",\"answers\":[\"a\",\"b\"],\"correct_answer\":\"a\",\"explanation\":\"e\"}]}]}");
        (void)kn_snprintf(p, sizeof(p), "%s/broken.json", dir);
        write_text_file(p, "{\"schema_version\":1,");

        kn_content_store_init(&store);
        assert(kn_content_load_dir(dir, &store, &err));
        assert(store.count == 1U);
        assert(store.skipped_count == 2U);
        assert(store.warning[0] != '\0');
        assert(strcmp(store.items[0]->template_id, "alpha") == 0);

        /* Reloading real repo content replaces the existing store cleanly. */
        assert(kn_content_load_dir("content_samples", &store, &err));
        assert(store.count == 5U);
        assert(strcmp(store.items[0]->template_id, "addition") == 0);
        found = kn_content_find_template(&store, "plants");
        assert(found != NULL);
        lesson = kn_content_find_lesson(found, found->lessons[0].id);
        assert(lesson != NULL && lesson->question_count > 0U);
        kn_content_store_free(&store);

        /* Clean up every file written into dir. */
        {
            const char *names[] = { "alpha.json", "manifest.json", ".hidden.json", "notes.txt", "mismatch.json", "broken.json" };
            size_t k;
            for (k = 0U; k < sizeof(names) / sizeof(names[0]); k++) {
                (void)kn_snprintf(p, sizeof(p), "%s/%s", dir, names[k]);
                remove_file_if_present(p);
            }
        }
        assert(rmdir(dir) == 0);
    }
}

static int g_launch_calls = 0;
static int g_close_calls = 0;

static void fake_close_session(void *ctx) {
    (void)ctx;
    g_close_calls++;
}

static bool fake_launch(void *ctx, KnGameSession *out_session, KnError *err) {
    (void)ctx;
    (void)err;
    g_launch_calls++;
    out_session->close_session = fake_close_session;
    out_session->ctx = NULL;
    return true;
}

static void test_games(void) {
    KnGameRegistry reg;
    KnGameManager mgr;
    KnGameMetadata meta;
    KnGameMetadata list[KN_MAX_GAMES];
    KnGameLauncher launcher;
    char ids[KN_MAX_GAMES][KN_MAX_ID];
    KnError err;
    size_t n;

    kn_games_registry_init(&reg);
    assert(kn_games_list(&reg, list, KN_MAX_GAMES) == 0U);
    assert(!kn_games_get(&reg, "alpha", &meta, &err));
    assert(strstr(err.message, "Game not registered: alpha") != NULL);
    assert(!kn_games_get_launcher(&reg, "alpha", &launcher, &err));

    memset(&meta, 0, sizeof(meta));
    (void)kn_snprintf(meta.id, sizeof(meta.id), "%s", "beta");
    (void)kn_snprintf(meta.name, sizeof(meta.name), "%s", "  Beta Game  ");
    (void)kn_snprintf(meta.description, sizeof(meta.description), "%s", "Second game");
    assert(kn_games_register(&reg, &meta, NULL, &err));
    assert(kn_games_get(&reg, "beta", &meta, &err));
    assert(strcmp(meta.name, "Beta Game") == 0);
    assert(strcmp(meta.version, "1") == 0);

    memset(&meta, 0, sizeof(meta));
    (void)kn_snprintf(meta.id, sizeof(meta.id), "%s", "alpha");
    (void)kn_snprintf(meta.name, sizeof(meta.name), "%s", "Alpha Game");
    launcher.launch = fake_launch;
    launcher.ctx = NULL;
    assert(kn_games_register(&reg, &meta, &launcher, &err));
    assert(!kn_games_register(&reg, &meta, &launcher, &err));
    assert(strstr(err.message, "Game is already registered: alpha") != NULL);

    memset(&meta, 0, sizeof(meta));
    (void)kn_snprintf(meta.id, sizeof(meta.id), "%s", "   ");
    (void)kn_snprintf(meta.name, sizeof(meta.name), "%s", "Empty Id");
    assert(!kn_games_register(&reg, &meta, NULL, &err));

    n = kn_games_list(&reg, list, KN_MAX_GAMES);
    assert(n == 2U);
    assert(strcmp(list[0].id, "alpha") == 0);
    assert(strcmp(list[1].id, "beta") == 0);

    assert(kn_games_get_launcher(&reg, "alpha", &launcher, &err));
    assert(!kn_games_get_launcher(&reg, "beta", &launcher, &err));
    assert(strstr(err.message, "No game implementation is registered for: beta") != NULL);

    /* Session manager lifecycle. */
    g_launch_calls = 0;
    g_close_calls = 0;
    kn_game_manager_init(&mgr, &reg);
    assert(kn_game_manager_launch(&mgr, "alpha", &err));
    assert(g_launch_calls == 1);
    assert(!kn_game_manager_launch(&mgr, "alpha", &err));
    assert(strstr(err.message, "Game is already running: alpha") != NULL);
    assert(g_launch_calls == 1);
    assert(!kn_game_manager_launch(&mgr, "beta", &err));
    assert(!kn_game_manager_launch(&mgr, "missing", &err));
    assert(kn_game_manager_running(&mgr, NULL, 0U) == 1U);

    assert(kn_game_manager_close(&mgr, "alpha", &err));
    assert(g_close_calls == 1);
    assert(!kn_game_manager_close(&mgr, "alpha", &err));
    assert(strstr(err.message, "Game is not running: alpha") != NULL);
    assert(kn_game_manager_running(&mgr, ids, KN_MAX_GAMES) == 0U);

    assert(kn_game_manager_launch(&mgr, "alpha", &err));
    (void)ids;
    kn_game_manager_shutdown(&mgr);
    assert(g_close_calls == 2);
    assert(kn_game_manager_running(&mgr, ids, KN_MAX_GAMES) == 0U);
}

static void test_audio(void) {
    KnError err;
    assert(!kn_audio_is_playing());
    kn_audio_stop();
    assert(!kn_audio_play("whatever.mp3", false, &err));
    assert(!kn_audio_play("", true, &err));
    assert(!kn_audio_play("/nonexistent/kidnet-missing-audio-file.wav", true, &err));
    assert(strstr(err.message, "Audio file not found") != NULL);
}

static void run_loopback_server_once(int server_fd, int status_code, const char *body_bytes, size_t body_len) {
    int client = accept(server_fd, NULL, NULL);
    if (client >= 0) {
        char req[512];
        ssize_t r = recv(client, req, sizeof(req) - 1U, 0);
        if (r > 0) {
            char hdr[256];
            int n = snprintf(hdr, sizeof(hdr),
                             "HTTP/1.1 %d Test\r\nContent-Type: application/json\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n",
                             status_code, body_len);
            if (n > 0) {
                size_t sent = 0U;
                size_t total = (size_t)n + body_len;
                char *resp = (char *)malloc(total);
                if (resp != NULL) {
                    memcpy(resp, hdr, (size_t)n);
                    memcpy(resp + n, body_bytes, body_len);
                    while (sent < total) {
                        ssize_t wn = send(client, resp + sent, total - sent, 0);
                        if (wn <= 0) break;
                        sent += (size_t)wn;
                    }
                    free(resp);
                }
            }
        }
        close(client);
    }
}

static void test_http_loopback(void) {
    int server_fd;
    struct sockaddr_in addr;
    socklen_t addr_len = sizeof(addr);
    int port;
    pid_t pid;
    char url[128];
    char body[512];
    KnHttpResult result;
    KnError err;
    int status = 0;
    static const char payload_with_nul[] = "ab\0cd";

    /* Test 1: 200 OK with embedded NUL byte -> bytes_received must use header offset, not strlen. */
    server_fd = socket(AF_INET, SOCK_STREAM, 0);
    assert(server_fd >= 0);
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = 0;
    assert(bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) == 0);
    assert(listen(server_fd, 1) == 0);
    assert(getsockname(server_fd, (struct sockaddr *)&addr, &addr_len) == 0);
    port = (int)ntohs(addr.sin_port);

    pid = fork();
    assert(pid >= 0);
    if (pid == 0) {
        run_loopback_server_once(server_fd, 200, payload_with_nul, 5U);
        close(server_fd);
        _exit(0);
    }
    close(server_fd);
    (void)kn_snprintf(url, sizeof(url), "http://127.0.0.1:%d/lesson.json", port);
    assert(kn_net_http_get(url, body, sizeof(body), &result, &err));
    assert(result.status_code == 200);
    assert(result.bytes_received == 5U);
    assert(memcmp(body, "ab\0cd", 5U) == 0);
    assert(strstr(result.content_type, "application/json") != NULL);
    assert(waitpid(pid, &status, 0) == pid);
    assert(WIFEXITED(status) && WEXITSTATUS(status) == 0);

    /* Test 2: non-2xx status fails with status code recorded. */
    server_fd = socket(AF_INET, SOCK_STREAM, 0);
    assert(server_fd >= 0);
    addr.sin_port = 0;
    assert(bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) == 0);
    assert(listen(server_fd, 1) == 0);
    assert(getsockname(server_fd, (struct sockaddr *)&addr, &addr_len) == 0);
    port = (int)ntohs(addr.sin_port);
    pid = fork();
    assert(pid >= 0);
    if (pid == 0) {
        run_loopback_server_once(server_fd, 404, "missing", 7U);
        close(server_fd);
        _exit(0);
    }
    close(server_fd);
    (void)kn_snprintf(url, sizeof(url), "http://127.0.0.1:%d/missing.json", port);
    assert(!kn_net_http_get(url, body, sizeof(body), &result, &err));
    assert(result.status_code == 404);
    assert(strstr(err.message, "404") != NULL);
    assert(waitpid(pid, &status, 0) == pid);
}

static void test_net_url_validation(void) {
    KnHttpResult result;
    KnError err;
    char body[128];
    assert(!kn_net_http_get("https://example.com/", body, sizeof(body), &result, &err));
    assert(strstr(err.message, "HTTPS") != NULL);
    assert(!kn_net_http_get("ftp://example.com/file", body, sizeof(body), &result, &err));
    assert(!kn_net_http_get("http://127.0.0.1:80/a\r\nX-Injected: yes", body, sizeof(body), &result, &err));
    assert(strstr(err.message, "control") != NULL);
    assert(!kn_net_http_get("http://127.0.0.1:80/has space", body, sizeof(body), &result, &err));
    assert(!kn_net_http_get("http://127.0.0.1:abc/port", body, sizeof(body), &result, &err));
    assert(!kn_net_http_get("http://127.0.0.1:[::1]/port", body, sizeof(body), &result, &err));
}

int main(void) {
    test_util();
    test_db_profile_progress();
    test_settings_and_parent();
    test_content();
    test_games();
    test_audio();
    test_net_url_validation();
    test_http_loopback();
    printf("All KidNet C tests passed.\n");
    return 0;
}
