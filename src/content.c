#include "content.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *kn_skip_ws(const char *p) {
    while (p != NULL && *p != '\0' && isspace((unsigned char)*p)) {
        p++;
    }
    return p;
}

static bool kn_parse_string(const char **pp, char *out, size_t out_size) {
    const char *p;
    size_t i = 0U;
    if (pp == NULL || *pp == NULL || out == NULL || out_size == 0U) {
        return false;
    }
    p = kn_skip_ws(*pp);
    if (*p != '"') {
        return false;
    }
    p++;
    while (*p != '\0' && *p != '"') {
        char c = *p++;
        if (c == '\\') {
            char e = *p++;
            switch (e) {
            case '"': c = '"'; break;
            case '\\': c = '\\'; break;
            case '/': c = '/'; break;
            case 'n': c = '\n'; break;
            case 'r': c = '\r'; break;
            case 't': c = '\t'; break;
            default: c = e; break;
            }
        }
        if (i + 1U < out_size) {
            out[i++] = c;
        }
    }
    if (*p != '"') {
        return false;
    }
    p++;
    out[i] = '\0';
    *pp = p;
    return true;
}

static bool kn_parse_int(const char **pp, int *out) {
    char *end = NULL;
    long v;
    const char *p = kn_skip_ws(*pp);
    if (p == NULL) {
        return false;
    }
    v = strtol(p, &end, 10);
    if (end == p) {
        return false;
    }
    *out = (int)v;
    *pp = end;
    return true;
}

static bool kn_consume(const char **pp, char ch) {
    const char *p = kn_skip_ws(*pp);
    if (p == NULL || *p != ch) {
        return false;
    }
    *pp = p + 1;
    return true;
}

static bool kn_parse_string_array(const char **pp, char out[][KN_MAX_TEXT], size_t max_items, size_t *out_count) {
    const char *p = kn_skip_ws(*pp);
    size_t count = 0U;
    if (p == NULL || *p != '[') {
        return false;
    }
    p++;
    p = kn_skip_ws(p);
    if (*p == ']') {
        *pp = p + 1;
        *out_count = 0U;
        return true;
    }
    while (*p != '\0') {
        char tmp[KN_MAX_TEXT];
        if (!kn_parse_string(&p, tmp, sizeof(tmp))) {
            return false;
        }
        if (count < max_items) {
            (void)kn_snprintf(out[count], KN_MAX_TEXT, "%s", tmp);
            count++;
        }
        p = kn_skip_ws(p);
        if (*p == ',') {
            p++;
            continue;
        }
        if (*p == ']') {
            p++;
            *pp = p;
            *out_count = count;
            return true;
        }
        return false;
    }
    return false;
}

/* Minimal JSON object parser tailored to our lesson schema. */
static bool kn_skip_value(const char **pp);

static bool kn_skip_object(const char **pp) {
    const char *p = *pp;
    if (!kn_consume(&p, '{')) return false;
    p = kn_skip_ws(p);
    if (*p == '}') { *pp = p + 1; return true; }
    while (*p != '\0') {
        char key[128];
        if (!kn_parse_string(&p, key, sizeof(key))) return false;
        if (!kn_consume(&p, ':')) return false;
        if (!kn_skip_value(&p)) return false;
        p = kn_skip_ws(p);
        if (*p == ',') { p++; continue; }
        if (*p == '}') { *pp = p + 1; return true; }
        return false;
    }
    return false;
}

static bool kn_skip_array(const char **pp) {
    const char *p = *pp;
    if (!kn_consume(&p, '[')) return false;
    p = kn_skip_ws(p);
    if (*p == ']') { *pp = p + 1; return true; }
    while (*p != '\0') {
        if (!kn_skip_value(&p)) return false;
        p = kn_skip_ws(p);
        if (*p == ',') { p++; continue; }
        if (*p == ']') { *pp = p + 1; return true; }
        return false;
    }
    return false;
}

static bool kn_skip_value(const char **pp) {
    const char *p = kn_skip_ws(*pp);
    if (*p == '"') {
        char tmp[KN_MAX_TEXT];
        bool ok = kn_parse_string(&p, tmp, sizeof(tmp));
        *pp = p;
        return ok;
    }
    if (*p == '{') { *pp = p; return kn_skip_object(pp); }
    if (*p == '[') { *pp = p; return kn_skip_array(pp); }
    if (strncmp(p, "true", 4) == 0) { *pp = p + 4; return true; }
    if (strncmp(p, "false", 5) == 0) { *pp = p + 5; return true; }
    if (strncmp(p, "null", 4) == 0) { *pp = p + 4; return true; }
    if (*p == '-' || isdigit((unsigned char)*p)) {
        char *end = NULL;
        (void)strtod(p, &end);
        if (end == p) return false;
        *pp = end;
        return true;
    }
    return false;
}

static bool kn_parse_question(const char **pp, KnQuestion *q) {
    const char *p = kn_skip_ws(*pp);
    char key[64];
    memset(q, 0, sizeof(*q));
    if (!kn_consume(&p, '{')) return false;
    p = kn_skip_ws(p);
    if (*p == '}') return false;
    while (*p != '\0') {
        if (!kn_parse_string(&p, key, sizeof(key))) return false;
        if (!kn_consume(&p, ':')) return false;
        if (strcmp(key, "id") == 0) {
            if (!kn_parse_string(&p, q->id, sizeof(q->id))) return false;
        } else if (strcmp(key, "prompt") == 0) {
            if (!kn_parse_string(&p, q->prompt, sizeof(q->prompt))) return false;
        } else if (strcmp(key, "answers") == 0) {
            if (!kn_parse_string_array(&p, q->answers, KN_MAX_ANSWERS, &q->answer_count)) return false;
        } else if (strcmp(key, "correct_answer") == 0) {
            if (!kn_parse_string(&p, q->correct_answer, sizeof(q->correct_answer))) return false;
        } else if (strcmp(key, "explanation") == 0) {
            if (!kn_parse_string(&p, q->explanation, sizeof(q->explanation))) return false;
        } else {
            if (!kn_skip_value(&p)) return false;
        }
        p = kn_skip_ws(p);
        if (*p == ',') { p++; continue; }
        if (*p == '}') { p++; *pp = p; break; }
        return false;
    }
    if (q->id[0] == '\0' || q->prompt[0] == '\0' || q->correct_answer[0] == '\0' || q->explanation[0] == '\0' || q->answer_count < 2U) {
        return false;
    }
    {
        size_t i;
        bool found = false;
        for (i = 0U; i < q->answer_count; i++) {
            if (strcmp(q->answers[i], q->correct_answer) == 0) { found = true; break; }
        }
        if (!found) return false;
    }
    return true;
}

static bool kn_parse_questions(const char **pp, KnLesson *lesson) {
    const char *p = kn_skip_ws(*pp);
    lesson->question_count = 0U;
    if (!kn_consume(&p, '[')) return false;
    p = kn_skip_ws(p);
    if (*p == ']') return false;
    while (*p != '\0') {
        if (lesson->question_count >= KN_MAX_QUESTIONS) return false;
        if (!kn_parse_question(&p, &lesson->questions[lesson->question_count])) return false;
        lesson->question_count++;
        p = kn_skip_ws(p);
        if (*p == ',') { p++; continue; }
        if (*p == ']') { p++; *pp = p; return true; }
        return false;
    }
    return false;
}

static bool kn_parse_lesson(const char **pp, KnLesson *lesson) {
    const char *p = kn_skip_ws(*pp);
    char key[64];
    memset(lesson, 0, sizeof(*lesson));
    if (!kn_consume(&p, '{')) return false;
    p = kn_skip_ws(p);
    if (*p == '}') return false;
    while (*p != '\0') {
        if (!kn_parse_string(&p, key, sizeof(key))) return false;
        if (!kn_consume(&p, ':')) return false;
        if (strcmp(key, "id") == 0) {
            if (!kn_parse_string(&p, lesson->id, sizeof(lesson->id))) return false;
        } else if (strcmp(key, "title") == 0) {
            if (!kn_parse_string(&p, lesson->title, sizeof(lesson->title))) return false;
        } else if (strcmp(key, "difficulty") == 0) {
            if (!kn_parse_string(&p, lesson->difficulty, sizeof(lesson->difficulty))) return false;
        } else if (strcmp(key, "questions") == 0) {
            if (!kn_parse_questions(&p, lesson)) return false;
        } else {
            if (!kn_skip_value(&p)) return false;
        }
        p = kn_skip_ws(p);
        if (*p == ',') { p++; continue; }
        if (*p == '}') { p++; *pp = p; break; }
        return false;
    }
    if (lesson->id[0] == '\0' || lesson->title[0] == '\0' || lesson->question_count == 0U) return false;
    if (lesson->difficulty[0] == '\0') (void)kn_snprintf(lesson->difficulty, sizeof(lesson->difficulty), "easy");
    return true;
}

static bool kn_parse_lessons(const char **pp, KnTemplate *tpl) {
    const char *p = kn_skip_ws(*pp);
    tpl->lesson_count = 0U;
    if (!kn_consume(&p, '[')) return false;
    p = kn_skip_ws(p);
    if (*p == ']') return false;
    while (*p != '\0') {
        if (tpl->lesson_count >= KN_MAX_LESSONS) return false;
        if (!kn_parse_lesson(&p, &tpl->lessons[tpl->lesson_count])) return false;
        tpl->lesson_count++;
        p = kn_skip_ws(p);
        if (*p == ',') { p++; continue; }
        if (*p == ']') { p++; *pp = p; return true; }
        return false;
    }
    return false;
}

static bool kn_parse_template_json(const char *json, KnTemplate *out, KnError *err) {
    const char *p = kn_skip_ws(json);
    char key[64];
    int schema_version = -1;
    memset(out, 0, sizeof(*out));
    if (!kn_consume(&p, '{')) { kn_error_set(err, "Template must be a JSON object"); return false; }
    p = kn_skip_ws(p);
    while (*p != '\0' && *p != '}') {
        if (!kn_parse_string(&p, key, sizeof(key))) { kn_error_set(err, "Invalid template JSON key"); return false; }
        if (!kn_consume(&p, ':')) { kn_error_set(err, "Invalid template JSON"); return false; }
        if (strcmp(key, "schema_version") == 0) {
            if (!kn_parse_int(&p, &schema_version)) { kn_error_set(err, "schema_version must be an integer"); return false; }
        } else if (strcmp(key, "template_id") == 0) {
            if (!kn_parse_string(&p, out->template_id, sizeof(out->template_id))) { kn_error_set(err, "Invalid template_id"); return false; }
        } else if (strcmp(key, "grade_band") == 0) {
            if (!kn_parse_string(&p, out->grade_band, sizeof(out->grade_band))) { kn_error_set(err, "Invalid grade_band"); return false; }
        } else if (strcmp(key, "subject") == 0) {
            if (!kn_parse_string(&p, out->subject, sizeof(out->subject))) { kn_error_set(err, "Invalid subject"); return false; }
        } else if (strcmp(key, "title") == 0) {
            if (!kn_parse_string(&p, out->title, sizeof(out->title))) { kn_error_set(err, "Invalid title"); return false; }
        } else if (strcmp(key, "lessons") == 0) {
            if (!kn_parse_lessons(&p, out)) { kn_error_set(err, "Invalid lessons array"); return false; }
        } else {
            if (!kn_skip_value(&p)) { kn_error_set(err, "Invalid template value"); return false; }
        }
        p = kn_skip_ws(p);
        if (*p == ',') { p++; p = kn_skip_ws(p); continue; }
        if (*p == '}') { p++; break; }
        kn_error_set(err, "Invalid template JSON structure");
        return false;
    }
    if (schema_version != 1) { kn_error_set(err, "schema_version must be 1"); return false; }
    if (out->template_id[0] == '\0' || out->grade_band[0] == '\0' || out->subject[0] == '\0' || out->title[0] == '\0') {
        kn_error_set(err, "Template is missing required fields");
        return false;
    }
    if (out->lesson_count == 0U) { kn_error_set(err, "Template must contain lessons"); return false; }
    kn_error_clear(err);
    return true;
}

static bool kn_has_json_suffix(const char *name) {
    size_t len;
    if (name == NULL) return false;
    len = strlen(name);
    return len > 5U && strcmp(name + len - 5U, ".json") == 0;
}

static int kn_cmp_template(const void *a, const void *b) {
    const KnTemplate *ta = (const KnTemplate *)a;
    const KnTemplate *tb = (const KnTemplate *)b;
    int c = strcmp(ta->subject, tb->subject);
    if (c != 0) return c;
    c = strcmp(ta->grade_band, tb->grade_band);
    if (c != 0) return c;
    return strcmp(ta->title, tb->title);
}

void kn_content_store_init(KnContentStore *store) {
    if (store == NULL) {
        return;
    }
    store->items = NULL;
    store->count = 0U;
    store->capacity = 0U;
}

void kn_content_store_free(KnContentStore *store) {
    if (store == NULL) {
        return;
    }
    free(store->items);
    store->items = NULL;
    store->count = 0U;
    store->capacity = 0U;
}

static bool kn_store_append(KnContentStore *store, const KnTemplate *tpl, KnError *err) {
    if (store->count >= KN_MAX_TEMPLATES) {
        kn_error_set(err, "Too many content templates");
        return false;
    }
    if (store->count >= store->capacity) {
        size_t new_cap = store->capacity == 0U ? 8U : store->capacity * 2U;
        KnTemplate *grown = (KnTemplate *)realloc(store->items, new_cap * sizeof(KnTemplate));
        if (grown == NULL) {
            kn_error_set(err, "Out of memory storing content");
            return false;
        }
        store->items = grown;
        store->capacity = new_cap;
    }
    store->items[store->count++] = *tpl;
    return true;
}

bool kn_content_load_dir(const char *dir, KnContentStore *store, KnError *err) {
    DIR *dp;
    struct dirent *ent;
    KnTemplate *tpl = NULL;
    if (dir == NULL || store == NULL) {
        kn_error_set(err, "Invalid content arguments");
        return false;
    }
    kn_content_store_free(store);
    tpl = (KnTemplate *)malloc(sizeof(KnTemplate));
    if (tpl == NULL) {
        kn_error_set(err, "Out of memory loading content");
        return false;
    }
    dp = opendir(dir);
    if (dp == NULL) {
        free(tpl);
        kn_error_setf(err, "Unable to open content directory", dir);
        return false;
    }
    while ((ent = readdir(dp)) != NULL) {
        char path[KN_MAX_PATH];
        char *data = NULL;
        KnError local;
        if (!kn_has_json_suffix(ent->d_name)) {
            continue;
        }
        if (!kn_path_join(path, sizeof(path), dir, ent->d_name)) {
            closedir(dp);
            free(tpl);
            kn_error_set(err, "Content path is too long");
            return false;
        }
        if (!kn_file_read_all(path, &data, NULL, &local)) {
            closedir(dp);
            free(tpl);
            kn_error_setf(err, "Unable to read content file", ent->d_name);
            return false;
        }
        if (!kn_parse_template_json(data, tpl, &local)) {
            free(data);
            closedir(dp);
            free(tpl);
            kn_error_setf(err, ent->d_name, local.message);
            return false;
        }
        free(data);
        if (!kn_store_append(store, tpl, err)) {
            closedir(dp);
            free(tpl);
            kn_content_store_free(store);
            return false;
        }
    }
    closedir(dp);
    free(tpl);
    if (store->count > 1U) {
        qsort(store->items, store->count, sizeof(store->items[0]), kn_cmp_template);
    }
    kn_error_clear(err);
    return true;
}

const KnTemplate *kn_content_find_template(const KnContentStore *store, const char *template_id) {
    size_t i;
    if (store == NULL || template_id == NULL) return NULL;
    for (i = 0U; i < store->count; i++) {
        if (strcmp(store->items[i].template_id, template_id) == 0) {
            return &store->items[i];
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
