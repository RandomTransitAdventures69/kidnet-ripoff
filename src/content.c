#include "content.h"

#include <ctype.h>
#include <dirent.h>
#include <stdlib.h>
#include <string.h>

#include "profile.h"

static const char *kn_ws(const char *p) {
    while (p != NULL && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) {
        p++;
    }
    return p;
}

static bool kn_skip_value(const char **pp) {
    return kn_json_skip_value(pp, NULL);
}

static bool kn_next_member(const char **pp, char *key, size_t key_size, bool *out_done) {
    const char *p = kn_ws(*pp);
    *out_done = false;
    if (*p == '{') {
        p = kn_ws(p + 1);
        if (*p == '}') {
            *out_done = true;
            *pp = p + 1;
            return true;
        }
    } else if (*p == ',') {
        p = kn_ws(p + 1);
        if (*p == '}') {
            return false; /* trailing comma */
        }
    } else if (*p == '}') {
        *out_done = true;
        *pp = p + 1;
        return true;
    } else {
        return false;
    }
    if (!kn_json_parse_string(&p, key, key_size, NULL)) {
        return false;
    }
    p = kn_ws(p);
    if (*p != ':') {
        return false;
    }
    *pp = p + 1;
    return true;
}

static bool kn_parse_string_field(const char **pp, char *out, size_t out_size, const char *field, KnError *err) {
    KnError local;
    if (!kn_json_parse_string(pp, out, out_size, &local)) {
        kn_error_setf(err, field, local.message);
        return false;
    }
    kn_trim(out);
    if (out[0] == '\0') {
        kn_error_setf(err, field, "must be a non-empty string");
        return false;
    }
    return true;
}

static bool kn_parse_schema_version(const char **pp, int *out) {
    const char *p = kn_ws(*pp);
    long v = 0L;
    if (*p < '0' || *p > '9') {
        return false;
    }
    while (*p >= '0' && *p <= '9') {
        v = v * 10L + (*p - '0');
        if (v > 1000000L) {
            return false;
        }
        p++;
    }
    *out = (int)v;
    *pp = p;
    return true;
}

static bool kn_valid_identifier(const char *id) {
    size_t i;
    if (id == NULL || !((id[0] >= 'A' && id[0] <= 'Z') || (id[0] >= 'a' && id[0] <= 'z') || (id[0] >= '0' && id[0] <= '9'))) {
        return false;
    }
    for (i = 1U; id[i] != '\0'; i++) {
        char c = id[i];
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) {
            return false;
        }
    }
    return true;
}

static void kn_free_lesson_fields(KnLesson *lesson) {
    if (lesson == NULL) {
        return;
    }
    free(lesson->questions);
    memset(lesson, 0, sizeof(*lesson));
}

void kn_content_template_free(KnTemplate *tpl) {
    size_t i;
    if (tpl == NULL) {
        return;
    }
    for (i = 0U; i < tpl->lesson_count; i++) {
        kn_free_lesson_fields(&tpl->lessons[i]);
    }
    free(tpl->lessons);
    memset(tpl, 0, sizeof(*tpl));
}

static bool kn_parse_answers(const char **pp, KnQuestion *q, KnError *err) {
    const char *p = kn_ws(*pp);
    size_t count = 0U;
    if (*p != '[') {
        kn_error_set(err, "answers must be an array");
        return false;
    }
    p = kn_ws(p + 1);
    if (*p == ']') {
        kn_error_set(err, "answers must contain at least two non-empty strings");
        return false;
    }
    for (;;) {
        char answer[KN_MAX_TEXT];
        if (count >= KN_MAX_ANSWERS) {
            kn_error_set(err, "Too many answers for one question");
            return false;
        }
        if (!kn_json_parse_string(&p, answer, sizeof(answer), err)) {
            return false;
        }
        kn_trim(answer);
        if (answer[0] == '\0') {
            kn_error_set(err, "answers must contain only non-empty strings");
            return false;
        }
        (void)kn_snprintf(q->answers[count], sizeof(q->answers[count]), "%s", answer);
        count++;
        p = kn_ws(p);
        if (*p == ',') {
            p = kn_ws(p + 1);
            continue;
        }
        if (*p == ']') {
            p++;
            break;
        }
        kn_error_set(err, "Invalid answers array");
        return false;
    }
    if (count < 2U) {
        kn_error_set(err, "answers must contain at least two non-empty strings");
        return false;
    }
    q->answer_count = count;
    *pp = p;
    return true;
}

static bool kn_parse_question(const char **pp, KnQuestion *q, KnError *err) {
    const char *p = *pp;
    char key[64];
    bool done = false;
    bool have_answers = false;
    memset(q, 0, sizeof(*q));
    p = kn_ws(p);
    if (*p != '{') {
        kn_error_set(err, "Question must be an object");
        return false;
    }
    while (!done) {
        if (!kn_next_member(&p, key, sizeof(key), &done)) {
            kn_error_set(err, "Invalid question object");
            return false;
        }
        if (done) break;
        if (strcmp(key, "id") == 0) {
            if (!kn_parse_string_field(&p, q->id, sizeof(q->id), "question.id", err)) return false;
        } else if (strcmp(key, "prompt") == 0) {
            if (!kn_parse_string_field(&p, q->prompt, sizeof(q->prompt), "question.prompt", err)) return false;
        } else if (strcmp(key, "answers") == 0) {
            if (!kn_parse_answers(&p, q, err)) return false;
            have_answers = true;
        } else if (strcmp(key, "correct_answer") == 0) {
            if (!kn_parse_string_field(&p, q->correct_answer, sizeof(q->correct_answer), "question.correct_answer", err)) return false;
        } else if (strcmp(key, "explanation") == 0) {
            if (!kn_parse_string_field(&p, q->explanation, sizeof(q->explanation), "question.explanation", err)) return false;
        } else {
            if (!kn_skip_value(&p)) {
                kn_error_set(err, "Invalid question field value");
                return false;
            }
        }
        p = kn_ws(p);
    }
    *pp = p;
    if (q->id[0] == '\0' || q->prompt[0] == '\0' || q->correct_answer[0] == '\0' || q->explanation[0] == '\0' || !have_answers) {
        kn_error_set(err, "Question is missing required fields");
        return false;
    }
    {
        size_t i;
        bool found = false;
        for (i = 0U; i < q->answer_count; i++) {
            if (strcmp(q->answers[i], q->correct_answer) == 0) {
                found = true;
                break;
            }
        }
        if (!found) {
            kn_error_set(err, "correct_answer must match one of its answers");
            return false;
        }
    }
    return true;
}

static bool kn_parse_questions(const char **pp, KnLesson *lesson, KnError *err) {
    const char *p = kn_ws(*pp);
    if (*p != '[') {
        kn_error_set(err, "questions must be a non-empty array");
        return false;
    }
    p = kn_ws(p + 1);
    if (*p == ']') {
        kn_error_set(err, "questions must be a non-empty array");
        return false;
    }
    while (*p != '\0') {
        KnQuestion q;
        size_t k;
        if (lesson->question_count >= KN_MAX_QUESTIONS) {
            kn_error_set(err, "Too many questions in lesson");
            return false;
        }
        if (!kn_parse_question(&p, &q, err)) {
            return false;
        }
        for (k = 0U; k < lesson->question_count; k++) {
            if (strcmp(lesson->questions[k].id, q.id) == 0) {
                kn_error_setf(err, "Duplicate question id", q.id);
                return false;
            }
        }
        if (lesson->question_count >= lesson->question_capacity) {
            size_t new_cap = lesson->question_capacity == 0U ? 4U : lesson->question_capacity * 2U;
            KnQuestion *grown;
            if (new_cap > KN_MAX_QUESTIONS) new_cap = KN_MAX_QUESTIONS;
            grown = (KnQuestion *)realloc(lesson->questions, new_cap * sizeof(KnQuestion));
            if (grown == NULL) {
                kn_error_set(err, "Out of memory loading questions");
                return false;
            }
            lesson->questions = grown;
            lesson->question_capacity = new_cap;
        }
        lesson->questions[lesson->question_count++] = q;
        p = kn_ws(p);
        if (*p == ',') {
            p = kn_ws(p + 1);
            continue;
        }
        if (*p == ']') {
            p++;
            *pp = p;
            return true;
        }
        kn_error_set(err, "Invalid questions array");
        return false;
    }
    return false;
}

static bool kn_parse_lesson(const char **pp, KnLesson *lesson, KnError *err) {
    const char *p = kn_ws(*pp);
    char key[64];
    bool done = false;
    memset(lesson, 0, sizeof(*lesson));
    if (*p != '{') {
        kn_error_set(err, "Lesson must be an object");
        return false;
    }
    while (!done) {
        if (!kn_next_member(&p, key, sizeof(key), &done)) {
            kn_error_set(err, "Invalid lesson object");
            return false;
        }
        if (done) break;
        if (strcmp(key, "id") == 0) {
            if (!kn_parse_string_field(&p, lesson->id, sizeof(lesson->id), "lesson.id", err)) return false;
        } else if (strcmp(key, "title") == 0) {
            if (!kn_parse_string_field(&p, lesson->title, sizeof(lesson->title), "lesson.title", err)) return false;
        } else if (strcmp(key, "difficulty") == 0) {
            if (!kn_parse_string_field(&p, lesson->difficulty, sizeof(lesson->difficulty), "lesson.difficulty", err)) return false;
        } else if (strcmp(key, "questions") == 0) {
            if (!kn_parse_questions(&p, lesson, err)) return false;
        } else if (strcmp(key, "metadata") == 0) {
            const char *v = kn_ws(p);
            if (*v != '{') {
                kn_error_set(err, "lesson.metadata must be an object");
                return false;
            }
            if (!kn_skip_value(&p)) {
                kn_error_set(err, "Invalid lesson.metadata");
                return false;
            }
        } else {
            if (!kn_skip_value(&p)) {
                kn_error_set(err, "Invalid lesson field value");
                return false;
            }
        }
        p = kn_ws(p);
    }
    *pp = p;
    if (lesson->id[0] == '\0' || lesson->title[0] == '\0' || lesson->difficulty[0] == '\0' || lesson->question_count == 0U) {
        kn_free_lesson_fields(lesson);
        kn_error_set(err, "Lesson is missing required fields");
        return false;
    }
    for (size_t i = 0U; lesson->difficulty[i] != '\0'; i++) {
        lesson->difficulty[i] = (char)tolower((unsigned char)lesson->difficulty[i]);
    }
    if (!kn_streq(lesson->difficulty, "easy") && !kn_streq(lesson->difficulty, "medium") && !kn_streq(lesson->difficulty, "hard")) {
        char diff[16];
        (void)kn_snprintf(diff, sizeof(diff), "%s", lesson->difficulty);
        kn_free_lesson_fields(lesson);
        kn_error_setf(err, "lesson.difficulty must be easy, medium, or hard", diff);
        return false;
    }
    return true;
}

static bool kn_parse_lessons(const char **pp, KnTemplate *tpl, KnError *err) {
    const char *p = kn_ws(*pp);
    if (*p != '[') {
        kn_error_set(err, "lessons must be a non-empty array");
        return false;
    }
    p = kn_ws(p + 1);
    if (*p == ']') {
        kn_error_set(err, "lessons must be a non-empty array");
        return false;
    }
    while (*p != '\0') {
        KnLesson lesson;
        size_t k;
        if (tpl->lesson_count >= KN_MAX_LESSONS) {
            kn_error_set(err, "Too many lessons in template");
            return false;
        }
        if (!kn_parse_lesson(&p, &lesson, err)) {
            kn_free_lesson_fields(&lesson);
            return false;
        }
        for (k = 0U; k < tpl->lesson_count; k++) {
            if (strcmp(tpl->lessons[k].id, lesson.id) == 0) {
                kn_error_setf(err, "Duplicate lesson id", lesson.id);
                free(lesson.questions);
                return false;
            }
        }
        if (tpl->lesson_count >= tpl->lesson_capacity) {
            size_t new_cap = tpl->lesson_capacity == 0U ? 4U : tpl->lesson_capacity * 2U;
            KnLesson *grown;
            if (new_cap > KN_MAX_LESSONS) new_cap = KN_MAX_LESSONS;
            grown = (KnLesson *)realloc(tpl->lessons, new_cap * sizeof(KnLesson));
            if (grown == NULL) {
                kn_error_set(err, "Out of memory loading lessons");
                free(lesson.questions);
                return false;
            }
            tpl->lessons = grown;
            tpl->lesson_capacity = new_cap;
        }
        tpl->lessons[tpl->lesson_count++] = lesson;
        p = kn_ws(p);
        if (*p == ',') {
            p = kn_ws(p + 1);
            continue;
        }
        if (*p == ']') {
            p++;
            *pp = p;
            return true;
        }
        kn_error_set(err, "Invalid lessons array");
        return false;
    }
    return false;
}

bool kn_content_parse_json(const char *json, const char *expected_id, KnTemplate *out, KnError *err) {
    const char *p;
    char key[64];
    bool done = false;
    int schema_version = -1;
    if (out == NULL || json == NULL) {
        kn_error_set(err, "Invalid template arguments");
        return false;
    }
    memset(out, 0, sizeof(*out));
    if (!kn_json_validate(json, err)) {
        return false;
    }
    p = kn_ws(json);
    if (*p != '{') {
        kn_error_set(err, "Template must be a JSON object");
        return false;
    }
    while (!done) {
        if (!kn_next_member(&p, key, sizeof(key), &done)) {
            kn_content_template_free(out);
            kn_error_set(err, "Invalid template JSON object");
            return false;
        }
        if (done) break;
        if (strcmp(key, "schema_version") == 0) {
            if (!kn_parse_schema_version(&p, &schema_version)) {
                kn_content_template_free(out);
                kn_error_set(err, "schema_version must be the integer 1");
                return false;
            }
        } else if (strcmp(key, "template_id") == 0) {
            if (!kn_parse_string_field(&p, out->template_id, sizeof(out->template_id), "template_id", err)) {
                kn_content_template_free(out);
                return false;
            }
        } else if (strcmp(key, "grade_band") == 0) {
            if (!kn_parse_string_field(&p, out->grade_band, sizeof(out->grade_band), "grade_band", err)) {
                kn_content_template_free(out);
                return false;
            }
        } else if (strcmp(key, "subject") == 0) {
            if (!kn_parse_string_field(&p, out->subject, sizeof(out->subject), "subject", err)) {
                kn_content_template_free(out);
                return false;
            }
        } else if (strcmp(key, "title") == 0) {
            if (!kn_parse_string_field(&p, out->title, sizeof(out->title), "title", err)) {
                kn_content_template_free(out);
                return false;
            }
        } else if (strcmp(key, "lessons") == 0) {
            if (!kn_parse_lessons(&p, out, err)) {
                kn_content_template_free(out);
                return false;
            }
        } else {
            if (!kn_skip_value(&p)) {
                kn_content_template_free(out);
                kn_error_set(err, "Invalid template field value");
                return false;
            }
        }
        p = kn_ws(p);
    }
    if (schema_version != 1) {
        kn_content_template_free(out);
        kn_error_set(err, "schema_version must be 1");
        return false;
    }
    if (out->template_id[0] == '\0' || out->grade_band[0] == '\0' || out->subject[0] == '\0' || out->title[0] == '\0' || out->lesson_count == 0U) {
        kn_content_template_free(out);
        kn_error_set(err, "Template is missing required fields");
        return false;
    }
    if (!kn_valid_identifier(out->template_id)) {
        kn_content_template_free(out);
        kn_error_set(err, "template_id may only contain letters, numbers, underscores, and hyphens");
        return false;
    }
    if (!kn_grade_band_valid(out->grade_band)) {
        char bad[64];
        (void)kn_snprintf(bad, sizeof(bad), "%s", out->grade_band);
        kn_content_template_free(out);
        kn_error_setf(err, "Unsupported grade_band", bad);
        return false;
    }
    if (expected_id != NULL && strcmp(out->template_id, expected_id) != 0) {
        char expected[KN_MAX_ID];
        (void)kn_snprintf(expected, sizeof(expected), "%s", expected_id);
        kn_content_template_free(out);
        kn_error_setf(err, "Template id mismatch with filename (expected)", expected);
        return false;
    }
    kn_error_clear(err);
    return true;
}

bool kn_content_load_file(const char *path, const char *expected_id, KnTemplate *out, KnError *err) {
    char *data = NULL;
    bool ok;
    if (path == NULL || out == NULL) {
        kn_error_set(err, "Invalid template file arguments");
        return false;
    }
    if (!kn_file_read_all(path, &data, NULL, err)) {
        return false;
    }
    ok = kn_content_parse_json(data, expected_id, out, err);
    free(data);
    return ok;
}

void kn_content_store_init(KnContentStore *store) {
    if (store == NULL) {
        return;
    }
    memset(store, 0, sizeof(*store));
}

void kn_content_store_free(KnContentStore *store) {
    size_t i;
    if (store == NULL) {
        return;
    }
    for (i = 0U; i < store->count; i++) {
        kn_content_template_free(store->items[i]);
        free(store->items[i]);
    }
    free(store->items);
    memset(store, 0, sizeof(*store));
}

static bool kn_has_json_suffix(const char *name) {
    size_t len;
    if (name == NULL || name[0] == '.') {
        return false;
    }
    len = strlen(name);
    return len > 5U && strcmp(name + len - 5U, ".json") == 0;
}

static bool kn_store_append(KnContentStore *store, KnTemplate *tpl, KnError *err) {
    if (store->count >= KN_MAX_TEMPLATES) {
        kn_error_set(err, "Too many content templates");
        return false;
    }
    if (store->count >= store->capacity) {
        size_t new_cap = store->capacity == 0U ? 8U : store->capacity * 2U;
        KnTemplate **grown;
        if (new_cap > KN_MAX_TEMPLATES) new_cap = KN_MAX_TEMPLATES;
        grown = (KnTemplate **)realloc(store->items, new_cap * sizeof(KnTemplate *));
        if (grown == NULL) {
            kn_error_set(err, "Out of memory storing content");
            return false;
        }
        store->items = grown;
        store->capacity = new_cap;
    }
    store->items[store->count++] = tpl;
    return true;
}

static int kn_cmp_template_ptr(const void *a, const void *b) {
    const KnTemplate *const *ta = (const KnTemplate *const *)a;
    const KnTemplate *const *tb = (const KnTemplate *const *)b;
    return strcmp((*ta)->template_id, (*tb)->template_id);
}

bool kn_content_load_dir(const char *dir, KnContentStore *store, KnError *err) {
    DIR *dp;
    struct dirent *ent;
    KnContentStore fresh;
    kn_content_store_init(&fresh);
    if (dir == NULL || store == NULL) {
        kn_error_set(err, "Invalid content arguments");
        return false;
    }
    dp = opendir(dir);
    if (dp == NULL) {
        kn_error_setf(err, "Unable to open content directory", dir);
        return false;
    }
    while ((ent = readdir(dp)) != NULL) {
        char path[KN_MAX_PATH];
        char stem[KN_MAX_ID];
        size_t nlen;
        KnTemplate *tpl;
        KnError local;
        if (!kn_has_json_suffix(ent->d_name)) {
            continue;
        }
        if (strcmp(ent->d_name, "manifest.json") == 0) {
            continue;
        }
        nlen = strlen(ent->d_name) - 5U;
        if (nlen == 0U || nlen >= sizeof(stem)) {
            fresh.skipped_count++;
            if (fresh.warning[0] == '\0') {
                (void)kn_snprintf(fresh.warning, sizeof(fresh.warning), "%s: filename stem is too long", ent->d_name);
            }
            continue;
        }
        memcpy(stem, ent->d_name, nlen);
        stem[nlen] = '\0';
        if (!kn_path_join(path, sizeof(path), dir, ent->d_name)) {
            continue;
        }
        if (!kn_path_is_file(path)) {
            continue;
        }
        tpl = (KnTemplate *)calloc(1U, sizeof(KnTemplate));
        if (tpl == NULL) {
            closedir(dp);
            kn_content_store_free(&fresh);
            kn_error_set(err, "Out of memory loading content");
            return false;
        }
        if (!kn_content_load_file(path, stem, tpl, &local)) {
            fresh.skipped_count++;
            if (fresh.warning[0] == '\0') {
                (void)kn_snprintf(fresh.warning, sizeof(fresh.warning), "%s: %s", ent->d_name, local.message);
            }
            free(tpl);
            continue;
        }
        if (!kn_store_append(&fresh, tpl, err)) {
            kn_content_template_free(tpl);
            free(tpl);
            closedir(dp);
            kn_content_store_free(&fresh);
            return false;
        }
    }
    closedir(dp);
    if (fresh.count > 1U) {
        qsort(fresh.items, fresh.count, sizeof(fresh.items[0]), kn_cmp_template_ptr);
    }
    kn_content_store_free(store);
    *store = fresh;
    kn_error_clear(err);
    return true;
}

const KnTemplate *kn_content_find_template(const KnContentStore *store, const char *template_id) {
    size_t i;
    if (store == NULL || template_id == NULL) return NULL;
    for (i = 0U; i < store->count; i++) {
        if (strcmp(store->items[i]->template_id, template_id) == 0) {
            return store->items[i];
        }
    }
    return NULL;
}

const KnLesson *kn_content_find_lesson(const KnTemplate *tpl, const char *lesson_id) {
    size_t i;
    if (tpl == NULL || lesson_id == NULL) return NULL;
    for (i = 0U; i < tpl->lesson_count; i++) {
        if (strcmp(tpl->lessons[i].id, lesson_id) == 0) {
            return &tpl->lessons[i];
        }
    }
    return NULL;
}
