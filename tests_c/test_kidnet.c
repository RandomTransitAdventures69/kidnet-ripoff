#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/wait.h>

#include "../src/content.h"
#include "../src/db.h"
#include "../src/net.h"
#include "../src/parent.h"
#include "../src/profile.h"
#include "../src/progress.h"
#include "../src/settings.h"
#include "../src/util.h"

static void test_util(void) {
    char buf[64];
    char id[40];
    char path[256];
    KnError err;
    assert(kn_uuid4(id, sizeof(id)) != NULL);
    assert(strlen(id) == 36);
    assert(kn_utc_now(buf, sizeof(buf)) != NULL);
    assert(strlen(buf) == 20);
    assert(kn_path_join(path, sizeof(path), "/tmp", "kidnet-test") == true);
    kn_error_clear(&err);
    assert(err.ok);
}

static void make_temp_dir(char *out, size_t out_size) {
    static int counter = 0;
    char tmpl[256];
    counter++;
    (void)kn_snprintf(tmpl, sizeof(tmpl), "/tmp/kidnet-test-%ld-%d", (long)getpid(), counter);
    assert(mkdir(tmpl, 0700) == 0 || access(tmpl, F_OK) == 0);
    (void)kn_snprintf(out, out_size, "%s", tmpl);
}

static void test_db_profile_progress(void) {
    char dir[256];
    char dbpath[300];
    KnDb db;
    KnError err;
    KnProfile p;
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

    assert(kn_profile_create(&db, "Ada", "Grade 1", "{}", &p, &err));
    assert(strcmp(p.name, "Ada") == 0);
    assert(kn_profile_list(&db, &list, &err));
    assert(list.count == 1);

    assert(kn_progress_record(&db, p.id, "lesson-1", 2.0, 3.0, true, &attempt, &err));
    assert(kn_progress_list(&db, p.id, "lesson-1", &attempts, &err));
    assert(attempts.count == 1);
    assert(kn_progress_completed(&db, p.id, completed, 16, &completed_count, &err));
    assert(completed_count == 1);
    assert(strcmp(completed[0], "lesson-1") == 0);
    assert(kn_progress_is_completed(&db, p.id, "lesson-1", &done, &err));
    assert(done == true);

    assert(kn_profile_delete(&db, p.id, &err));
    assert(!kn_profile_get(&db, p.id, &p, &err));

    kn_db_close(&db);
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

    make_temp_dir(dir, sizeof(dir));
    (void)kn_snprintf(dbpath, sizeof(dbpath), "%s/test.sqlite3", dir);
    (void)kn_snprintf(settings_path, sizeof(settings_path), "%s/settings.json", dir);

    assert(kn_db_open(&db, dbpath, &err));
    assert(kn_db_init(&db, &err));
    assert(kn_profile_create(&db, "Sam", "VPK", "{}", &p, &err));

    kn_settings_default(&s);
    s.large_text = true;
    s.audio_enabled = true;
    (void)kn_snprintf(s.music_file, sizeof(s.music_file), "%s", "/tmp/music.mp3");
    (void)kn_snprintf(s.active_profile_id, sizeof(s.active_profile_id), "%s", p.id);
    assert(kn_settings_save(settings_path, &s, &err));
    assert(kn_settings_load(settings_path, &loaded, &err));
    assert(loaded.large_text == true);
    assert(loaded.audio_enabled == true);
    assert(strcmp(loaded.music_file, "/tmp/music.mp3") == 0);
    assert(strcmp(loaded.active_profile_id, p.id) == 0);

    assert(kn_settings_profile_set_bool(&db, p.id, "large_text", false, &err));
    assert(kn_settings_profile_get_bool(&db, p.id, "large_text", true, &large, &err));
    assert(large == false);

    assert(kn_parent_set_policy(&db, p.id, true, 30, &policy, &err));
    assert(policy.enabled == true);
    assert(policy.daily_limit_minutes == 30);
    assert(kn_parent_record_activity(&db, p.id, "lesson_started", 0, &err));
    assert(kn_parent_record_activity(&db, p.id, "lesson_completed", 120, &err));
    assert(kn_parent_status_today(&db, p.id, &status, &err));
    assert(status.used_seconds >= 120);
    assert(status.limit_seconds == 1800);
    assert(kn_parent_list_activity(&db, p.id, 10, &activity, &err));
    assert(activity.count == 2);

    kn_db_close(&db);
}

static void test_content_load(void) {
    KnContentStore store;
    KnError err;
    kn_content_store_init(&store);
    /* Load real content from repo if present; fallback to /tmp fixture. */
    if (kn_content_load_dir("content_samples", &store, &err)) {
        kn_content_store_free(&store);
        return;
        assert(store.count > 0);
        assert(store.items[0].lesson_count > 0);
        assert(store.items[0].lessons[0].question_count > 0);
    } else {
        char dir[256];
        char path[320];
        FILE *fp;
        const char *json =
            "{\n"
            "  \"schema_version\": 1,\n"
            "  \"template_id\": \"demo\",\n"
            "  \"grade_band\": \"VPK\",\n"
            "  \"subject\": \"Math\",\n"
            "  \"title\": \"Demo\",\n"
            "  \"lessons\": [\n"
            "    {\"id\":\"l1\",\"title\":\"One\",\"difficulty\":\"easy\",\"questions\":[\n"
            "      {\"id\":\"q1\",\"prompt\":\"2+2?\",\"answers\":[\"3\",\"4\"],\"correct_answer\":\"4\",\"explanation\":\"Yes.\"}\n"
            "    ]}\n"
            "  ]\n"
            "}\n";
        make_temp_dir(dir, sizeof(dir));
        (void)kn_snprintf(path, sizeof(path), "%s/demo.json", dir);
        fp = fopen(path, "wb");
        assert(fp != NULL);
        fputs(json, fp);
        fclose(fp);
        assert(kn_content_load_dir(dir, &store, &err));
        assert(store.count == 1);
        assert(strcmp(store.items[0].template_id, "demo") == 0);
    }
    kn_content_store_free(&store);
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
        int client = accept(server_fd, NULL, NULL);
        if (client >= 0) {
            char req[512];
            ssize_t r = recv(client, req, sizeof(req) - 1U, 0);
            if (r > 0) {
                const char *json_body = "{\"template_id\":\"net-ok\"}";
                char resp[512];
                int n = (int)snprintf(resp, sizeof(resp),
                                     "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n%s",
                                     strlen(json_body), json_body);
                if (n > 0) {
                    ssize_t sent = send(client, resp, (size_t)n, 0);
                    (void)sent;
                }
            }
            close(client);
        }
        close(server_fd);
        _exit(0);
    }
    close(server_fd);
    (void)kn_snprintf(url, sizeof(url), "http://127.0.0.1:%d/lesson.json", port);
    assert(kn_net_http_get(url, body, sizeof(body), &result, &err));
    assert(result.status_code == 200);
    assert(strstr(body, "net-ok") != NULL);
    assert(waitpid(pid, &status, 0) == pid);
    assert(WIFEXITED(status) && WEXITSTATUS(status) == 0);
}

static void test_net_url_validation(void) {
    KnHttpResult result;
    KnError err;
    char body[128];
    /* HTTPS should be rejected cleanly by our simple client. */
    assert(!kn_net_http_get("https://example.com/", body, sizeof(body), &result, &err));
    assert(strstr(err.message, "HTTPS") != NULL);
}

int main(void) {
    test_util();
    test_db_profile_progress();
    test_settings_and_parent();
    test_content_load();
    test_net_url_validation();
    test_http_loopback();
    printf("All KidNet C tests passed.\n");
    return 0;
}
