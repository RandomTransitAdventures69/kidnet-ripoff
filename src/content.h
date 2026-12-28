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
    char difficulty[32];
    KnQuestion questions[KN_MAX_QUESTIONS];
    size_t question_count;
} KnLesson;

typedef struct {
    char template_id[KN_MAX_ID];
    char grade_band[64];
    char subject[128];
    char title[KN_MAX_TEXT];
    KnLesson lessons[KN_MAX_LESSONS];
    size_t lesson_count;
} KnTemplate;

typedef struct {
    KnTemplate *items;
    size_t count;
    size_t capacity;
} KnContentStore;

void kn_content_store_init(KnContentStore *store);
void kn_content_store_free(KnContentStore *store);
bool kn_content_load_dir(const char *dir, KnContentStore *store, KnError *err);
const KnTemplate *kn_content_find_template(const KnContentStore *store, const char *template_id);
const KnLesson *kn_content_find_lesson(const KnTemplate *tpl, const char *lesson_id);

#endif
