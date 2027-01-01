#ifndef KIDNET_CONTENT_H
#define KIDNET_CONTENT_H

#include <stdbool.h>
#include <stddef.h>

#include "util.h"

typedef struct {
    char id[KN_MAX_ID];
    char prompt[KN_MAX_TEXT];
    char answers[KN_MAX_ANSWERS][KN_MAX_TEXT];
    size_t answer_count;
    char correct_answer[KN_MAX_TEXT];
    char explanation[KN_MAX_TEXT];
} KnQuestion;

typedef struct {
    char id[KN_MAX_ID];
    char title[KN_MAX_TEXT];
    char difficulty[16];
    KnQuestion *questions;
    size_t question_count;
    size_t question_capacity;
} KnLesson;

typedef struct {
    char template_id[KN_MAX_ID];
    char grade_band[64];
    char subject[KN_MAX_NAME];
    char title[KN_MAX_TEXT];
    KnLesson *lessons;
    size_t lesson_count;
    size_t lesson_capacity;
} KnTemplate;

typedef struct {
    KnTemplate **items;
    size_t count;
    size_t capacity;
    size_t skipped_count;
    char warning[256];
} KnContentStore;

void kn_content_store_init(KnContentStore *store);
void kn_content_store_free(KnContentStore *store);
void kn_content_template_free(KnTemplate *tpl);

/* Parse and validate a schema-version-1 lesson template. If expected_id is not
 * NULL, template_id must match it. out is zero-initialized on entry and cleaned
 * up on failure (caller must not pass an already-populated out). */
bool kn_content_parse_json(const char *json, const char *expected_id, KnTemplate *out, KnError *err);
bool kn_content_load_file(const char *path, const char *expected_id, KnTemplate *out, KnError *err);

/* Load all *.json templates (excluding manifest.json) in dir. Invalid files are
 * skipped non-fatally and reported via store->skipped_count / store->warning.
 * Fails only if dir cannot be opened or memory allocation fails. */
bool kn_content_load_dir(const char *dir, KnContentStore *store, KnError *err);
const KnTemplate *kn_content_find_template(const KnContentStore *store, const char *template_id);
const KnLesson *kn_content_find_lesson(const KnTemplate *tpl, const char *lesson_id);

#endif
