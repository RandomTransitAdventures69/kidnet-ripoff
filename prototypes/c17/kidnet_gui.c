#ifdef __APPLE__
#define GL_SILENCE_DEPRECATION
#endif

#define NK_INCLUDE_FIXED_TYPES
#define NK_INCLUDE_STANDARD_IO
#define NK_INCLUDE_STANDARD_VARARGS
#define NK_INCLUDE_DEFAULT_ALLOCATOR
#define NK_INCLUDE_VERTEX_BUFFER_OUTPUT
#define NK_INCLUDE_FONT_BAKING
#define NK_INCLUDE_DEFAULT_FONT
#define NK_IMPLEMENTATION
#include "nuklear.h"

#define NK_GLFW_GL2_IMPLEMENTATION
#include "nuklear_glfw_gl2.h"

#include "kidnet_data.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define GRADE_COUNT 9
#define UI_MESSAGE_SIZE 256
#define ACTIVITY_LIMIT 12
#define MAX_SUBJECTS 64

typedef enum {
    PAGE_HOME,
    PAGE_LESSONS,
    PAGE_QUIZ,
    PAGE_PROFILES,
    PAGE_PARENTS,
    PAGE_GAMES,
    PAGE_SETTINGS
} Page;

typedef struct {
    KnApp data;
    Page page;
    int grade_filter;
    int subject_filter;
    char subjects[MAX_SUBJECTS][64];
    size_t subject_count;
    KnProfile profiles[KN_MAX_PROFILES];
    size_t profile_count;
    size_t selected_profile;
    char active_profile_id[64];
    char learner_name[128];
    int grade_index;
    bool profile_form_open;
    bool editing_profile;
    bool confirm_delete;
    char selected_lesson_id[96];
    KnLessonContent lesson_content;
    size_t question_index;
    int selected_answer;
    unsigned quiz_score;
    bool answered;
    bool quiz_saved;
    time_t lesson_started_at;
    KnScreenTimePolicy policy;
    KnActivityEvent activity[ACTIVITY_LIMIT];
    size_t activity_count;
    bool large_text;
    bool reduce_motion;
    bool learner_large_text;
    bool profile_large_text_override;
    struct nk_font *normal_font;
    struct nk_font *large_font;
    char message[UI_MESSAGE_SIZE];
    bool has_error;
} AppState;

static const char *const grade_bands[GRADE_COUNT] = {
    "VPK", "Pre-K", "Kindergarten", "Grade 1", "Grade 2",
    "Grade 3", "Grade 4", "Grade 5", "Grades 6-8"
};

static const char *const nav_labels[] = {
    "Home", "Lessons", "Profiles", "Grown-ups", "Games", "Settings"
};

static const Page nav_pages[] = {
    PAGE_HOME, PAGE_LESSONS, PAGE_PROFILES, PAGE_PARENTS, PAGE_GAMES, PAGE_SETTINGS
};

static struct nk_color rgb(unsigned char red, unsigned char green,
                           unsigned char blue, unsigned char alpha)
{
    return nk_rgba(red, green, blue, alpha);
}

static void set_message(AppState *state, const char *message, bool is_error)
{
    (void)snprintf(state->message, sizeof(state->message), "%s", message);
    state->has_error = is_error;
}

static void set_data_message(AppState *state)
{
    set_message(state, state->data.error, true);
}

static void set_theme(struct nk_context *ctx)
{
    ctx->style.window.background = rgb(22, 45, 95, 255);
    ctx->style.window.border_color = rgb(255, 188, 56, 255);
    ctx->style.window.border = 5.0f;
    ctx->style.window.rounding = 16.0f;
    ctx->style.window.padding = nk_vec2(20.0f, 17.0f);
    ctx->style.window.spacing = nk_vec2(14.0f, 12.0f);
    ctx->style.window.header.normal.data.color = rgb(103, 57, 169, 255);
    ctx->style.window.header.hover.data.color = rgb(124, 72, 194, 255);
    ctx->style.window.header.active.data.color = rgb(124, 72, 194, 255);

    ctx->style.button.normal.data.color = rgb(255, 200, 67, 255);
    ctx->style.button.hover.data.color = rgb(188, 245, 113, 255);
    ctx->style.button.active.data.color = rgb(255, 139, 57, 255);
    ctx->style.button.border_color = rgb(255, 239, 158, 255);
    ctx->style.button.text_background = rgb(255, 200, 67, 255);
    ctx->style.button.text_normal = rgb(42, 39, 86, 255);
    ctx->style.button.text_hover = rgb(35, 48, 75, 255);
    ctx->style.button.text_active = rgb(42, 39, 86, 255);
    ctx->style.button.border = 2.0f;
    ctx->style.button.rounding = 12.0f;
    ctx->style.button.padding = nk_vec2(10.0f, 8.0f);
}

static bool refresh_profiles(AppState *state)
{
    if (!kn_list_profiles(&state->data, state->profiles, KN_MAX_PROFILES,
                          &state->profile_count)) {
        set_data_message(state);
        return false;
    }
    return true;
}

static bool load_settings(AppState *state)
{
    char value[128];
    if (!kn_get_active_profile(&state->data, state->active_profile_id)) {
        set_data_message(state);
        return false;
    }
    if (!kn_get_system_setting(&state->data, "large_text", value, sizeof(value))) {
        set_data_message(state);
        return false;
    }
    state->large_text = strcmp(value, "true") == 0;
    if (!kn_get_system_setting(&state->data, "reduce_motion", value, sizeof(value))) {
        set_data_message(state);
        return false;
    }
    state->reduce_motion = strcmp(value, "true") == 0;
    return true;
}

static bool load_policy(AppState *state);

static KnProfile *active_profile(AppState *state)
{
    size_t i;
    for (i = 0; i < state->profile_count; i++) {
        if (strcmp(state->profiles[i].id, state->active_profile_id) == 0) {
            return &state->profiles[i];
        }
    }
    return NULL;
}

static void load_profile_large_text(AppState *state)
{
    char value[64];
    if (state->active_profile_id[0] == '\0') {
        state->profile_large_text_override = false;
        state->learner_large_text = state->large_text;
        return;
    }
    if (!kn_get_profile_setting(&state->data, state->active_profile_id,
                                "large_text", value, sizeof(value))) {
        set_data_message(state);
        return;
    }
    state->profile_large_text_override = value[0] != '\0';
    state->learner_large_text = state->profile_large_text_override
        ? strcmp(value, "true") == 0 : state->large_text;
}

static void apply_font(struct nk_context *ctx, const AppState *state)
{
    const KnProfile *profile = NULL;
    bool use_large = state->large_text;
    size_t i;
    for (i = 0; i < state->profile_count; i++) {
        if (strcmp(state->profiles[i].id, state->active_profile_id) == 0) {
            profile = &state->profiles[i];
            break;
        }
    }
    if (profile != NULL) {
        use_large = state->learner_large_text;
    }
    if (state->large_font != NULL && state->normal_font != NULL) {
        nk_style_set_font(ctx, use_large ? &state->large_font->handle
                                         : &state->normal_font->handle);
    }
}

static KnLesson *selected_lesson(AppState *state)
{
    size_t i;
    for (i = 0; i < state->data.lesson_count; i++) {
        if (strcmp(state->data.lessons[i].id, state->selected_lesson_id) == 0) {
            return &state->data.lessons[i];
        }
    }
    return NULL;
}

static void load_subjects(AppState *state)
{
    size_t i;
    for (i = 0; i < state->data.lesson_count; i++) {
        size_t subject_index;
        bool found = false;
        for (subject_index = 0; subject_index < state->subject_count; subject_index++) {
            if (strcmp(state->subjects[subject_index],
                       state->data.lessons[i].subject) == 0) {
                found = true;
                break;
            }
        }
        if (!found && state->subject_count < MAX_SUBJECTS) {
            (void)snprintf(state->subjects[state->subject_count++], 64, "%s",
                           state->data.lessons[i].subject);
        }
    }
}

static void set_active_profile(AppState *state, const KnProfile *profile)
{
    if (!kn_set_active_profile(&state->data, profile->id)) {
        set_data_message(state);
        return;
    }
    (void)snprintf(state->active_profile_id, sizeof(state->active_profile_id),
                   "%s", profile->id);
    load_profile_large_text(state);
    state->page = PAGE_HOME;
    (void)load_policy(state);
    set_message(state, "Learner profile selected.", false);
}

static bool load_policy(AppState *state)
{
    if (state->active_profile_id[0] == '\0') {
        memset(&state->policy, 0, sizeof(state->policy));
        state->activity_count = 0;
        return true;
    }
    if (!kn_get_policy(&state->data, state->active_profile_id, &state->policy) ||
        !kn_list_activity(&state->data, state->active_profile_id, state->activity,
                          ACTIVITY_LIMIT, &state->activity_count)) {
        set_data_message(state);
        return false;
    }
    return true;
}

static bool completed_contains(const char ids[KN_MAX_LESSONS][96], size_t count,
                               const char *lesson_id)
{
    size_t i;
    for (i = 0; i < count; i++) {
        if (strcmp(ids[i], lesson_id) == 0) return true;
    }
    return false;
}

static unsigned completed_count(AppState *state)
{
    char ids[KN_MAX_LESSONS][96];
    size_t count = 0;
    if (state->active_profile_id[0] == '\0' ||
        !kn_completed_lessons(&state->data, state->active_profile_id, ids, &count)) {
        return 0;
    }
    return (unsigned)count;
}

static bool start_lesson(AppState *state, const KnLesson *lesson)
{
    if (state->active_profile_id[0] == '\0') {
        set_message(state, "Choose or create a learner profile first.", true);
        state->page = PAGE_PROFILES;
        return false;
    }
    if (!load_policy(state)) return false;
    if (state->policy.enabled && state->policy.has_daily_limit &&
        state->policy.used_today_seconds >= state->policy.daily_limit_minutes * 60U) {
        set_message(state, "Today's screen-time limit has been reached.", true);
        return false;
    }
    if (!kn_load_lesson(&state->data, lesson, &state->lesson_content)) {
        set_data_message(state);
        return false;
    }
    (void)snprintf(state->selected_lesson_id, sizeof(state->selected_lesson_id),
                   "%s", lesson->id);
    state->question_index = 0;
    state->selected_answer = -1;
    state->quiz_score = 0;
    state->answered = false;
    state->quiz_saved = false;
    state->lesson_started_at = time(NULL);
    if (!kn_record_activity(&state->data, state->active_profile_id,
                            "lesson_started", 0)) {
        set_data_message(state);
        return false;
    }
    state->page = PAGE_QUIZ;
    return true;
}

static void save_quiz_attempt(AppState *state)
{
    unsigned duration = 0;
    time_t now = time(NULL);
    if (now > state->lesson_started_at) {
        duration = (unsigned)(now - state->lesson_started_at);
    }
    if (!kn_record_attempt(&state->data, state->active_profile_id,
                           state->selected_lesson_id, state->quiz_score,
                           (unsigned)state->lesson_content.question_count)) {
        set_data_message(state);
        return;
    }
    if (!kn_record_activity(&state->data, state->active_profile_id,
                            "lesson_completed", duration)) {
        set_data_message(state);
        return;
    }
    state->quiz_saved = true;
    set_message(state, "Progress saved on this device.", false);
}

static void check_answer(AppState *state)
{
    const KnQuestion *question;
    if (state->answered || state->selected_answer < 0 ||
        state->question_index >= state->lesson_content.question_count) {
        return;
    }
    question = &state->lesson_content.questions[state->question_index];
    if (strcmp(question->answers[state->selected_answer],
               question->correct_answer) == 0) {
        state->quiz_score++;
    }
    state->answered = true;
}

static void next_question(AppState *state)
{
    state->question_index++;
    state->answered = false;
    state->selected_answer = -1;
    if (state->question_index >= state->lesson_content.question_count) {
        save_quiz_attempt(state);
    }
}

static void create_or_update_profile(AppState *state)
{
    KnProfile profile;
    if (state->editing_profile) {
        if (state->selected_profile >= state->profile_count) return;
        profile = state->profiles[state->selected_profile];
        (void)snprintf(profile.name, sizeof(profile.name), "%s", state->learner_name);
        (void)snprintf(profile.grade_band, sizeof(profile.grade_band), "%s",
                       grade_bands[state->grade_index]);
        if (!kn_update_profile(&state->data, &profile)) {
            set_data_message(state);
            return;
        }
        if (strcmp(state->active_profile_id, profile.id) == 0) {
            set_active_profile(state, &profile);
        }
        state->editing_profile = false;
        state->profile_form_open = false;
        (void)refresh_profiles(state);
        set_message(state, "Learner profile updated.", false);
        return;
    }
    if (!kn_create_profile(&state->data, state->learner_name,
                           grade_bands[state->grade_index], &profile)) {
        set_data_message(state);
        return;
    }
    if (!kn_set_active_profile(&state->data, profile.id)) {
        set_data_message(state);
        return;
    }
    (void)snprintf(state->active_profile_id, sizeof(state->active_profile_id),
                   "%s", profile.id);
    state->learner_large_text = state->large_text;
    state->profile_large_text_override = false;
    state->learner_name[0] = '\0';
    state->profile_form_open = false;
    (void)refresh_profiles(state);
    state->page = PAGE_HOME;
    set_message(state, "Welcome to KidNet! Your profile is saved.", false);
}

static void toggle_delete_profile(AppState *state)
{
    if (state->selected_profile >= state->profile_count) return;
    if (!state->confirm_delete) {
        state->confirm_delete = true;
        return;
    }
    if (!kn_delete_profile(&state->data,
                           state->profiles[state->selected_profile].id)) {
        set_data_message(state);
        return;
    }
    if (strcmp(state->active_profile_id,
               state->profiles[state->selected_profile].id) == 0) {
        state->active_profile_id[0] = '\0';
        if (!kn_set_active_profile(&state->data, NULL)) {
            set_data_message(state);
            return;
        }
    }
    state->confirm_delete = false;
    state->editing_profile = false;
    (void)refresh_profiles(state);
    if (state->profile_count == 0) state->page = PAGE_PROFILES;
    set_message(state, "Profile and its saved data deleted.", false);
}

static void save_system_bool(AppState *state, const char *key, bool value)
{
    if (!kn_set_system_setting(&state->data, key, value ? "true" : "false")) {
        set_data_message(state);
    } else {
        set_message(state, "Preference saved.", false);
    }
}

static void draw_navigation(struct nk_context *ctx, AppState *state)
{
    size_t i;
    nk_layout_row_dynamic(ctx, 44.0f, 6);
    for (i = 0; i < 6; i++) {
        if (nk_button_label(ctx, nav_labels[i])) {
            if (state->active_profile_id[0] == '\0' &&
                nav_pages[i] != PAGE_PROFILES) {
                state->page = PAGE_PROFILES;
                set_message(state, "Create or choose a learner profile first.", false);
            } else {
                state->page = nav_pages[i];
                state->confirm_delete = false;
                if (state->page == PAGE_PARENTS) (void)load_policy(state);
            }
        }
    }
}

static void draw_home(struct nk_context *ctx, AppState *state)
{
    KnProfile *profile = active_profile(state);
    unsigned done = completed_count(state);
    size_t i;

    nk_layout_row_dynamic(ctx, 38.0f, 1);
    if (profile != NULL) {
        nk_labelf(ctx, NK_TEXT_LEFT, "Hi, %s! Welcome to your learning clubhouse.",
                  profile->name);
    } else {
        nk_label(ctx, "Welcome to the KidNet Learning Clubhouse!", NK_TEXT_LEFT);
    }
    nk_layout_row_dynamic(ctx, 28.0f, 1);
    nk_label(ctx, "Pick a colorful doorway and discover something new.",
             NK_TEXT_LEFT);

    nk_layout_row_dynamic(ctx, 205.0f, 3);
    for (i = 0; i < 3; i++) {
        static const char *const cards[] = {
            "Lesson library", "Learner profiles", "Grown-ups"
        };
        if (nk_group_begin(ctx, cards[i],
                           NK_WINDOW_BORDER | NK_WINDOW_NO_SCROLLBAR)) {
            nk_layout_row_dynamic(ctx, 38.0f, 1);
            if (i == 0) nk_label(ctx, "Math, reading, science and more", NK_TEXT_LEFT);
            else if (i == 1) nk_label(ctx, "Your own place to learn", NK_TEXT_LEFT);
            else nk_label(ctx, "Family time controls", NK_TEXT_LEFT);
            nk_layout_row_dynamic(ctx, 42.0f, 1);
            if (nk_button_label(ctx, i == 0 ? "Browse lessons" :
                                     i == 1 ? "Manage learners" : "Open controls")) {
                state->page = i == 0 ? PAGE_LESSONS :
                              i == 1 ? PAGE_PROFILES : PAGE_PARENTS;
            }
            nk_group_end(ctx);
        }
    }

    nk_layout_row_dynamic(ctx, 42.0f, 1);
    nk_labelf(ctx, NK_TEXT_LEFT, "Lessons completed: %u of %u",
              done, (unsigned)state->data.lesson_count);
    if (profile != NULL) {
        nk_layout_row_dynamic(ctx, 28.0f, 1);
        nk_labelf(ctx, NK_TEXT_LEFT, "Learning level: %s", profile->grade_band);
    }
}

static void draw_lessons(struct nk_context *ctx, AppState *state)
{
    char completed[KN_MAX_LESSONS][96];
    size_t matches[KN_MAX_LESSONS];
    size_t match_count = 0;
    size_t completed_total = 0;
    size_t i;

    nk_layout_row_dynamic(ctx, 34.0f, 1);
    nk_label(ctx, "Choose a lesson. Completed lessons have a star.", NK_TEXT_LEFT);
    nk_layout_row_dynamic(ctx, 38.0f, 2);
    if (nk_combo_begin_label(ctx,
            state->grade_filter < 0 ? "All grade bands" : grade_bands[state->grade_filter],
            nk_vec2(260.0f, 260.0f))) {
        nk_layout_row_dynamic(ctx, 30.0f, 1);
        if (nk_combo_item_label(ctx, "All grade bands", NK_TEXT_LEFT)) {
            state->grade_filter = -1;
        }
        for (i = 0; i < GRADE_COUNT; i++) {
            if (nk_combo_item_label(ctx, grade_bands[i], NK_TEXT_LEFT)) {
                state->grade_filter = (int)i;
            }
        }
        nk_combo_end(ctx);
    }
    {
        const char *selected_subject = state->subject_filter == 0
            ? "All subjects" : state->subjects[state->subject_filter - 1];
        if (nk_combo_begin_label(ctx, selected_subject, nk_vec2(260.0f, 260.0f))) {
            nk_layout_row_dynamic(ctx, 30.0f, 1);
            if (nk_combo_item_label(ctx, "All subjects", NK_TEXT_LEFT)) {
                state->subject_filter = 0;
            }
            for (i = 0; i < state->subject_count; i++) {
                if (nk_combo_item_label(ctx, state->subjects[i], NK_TEXT_LEFT)) {
                    state->subject_filter = (int)i + 1;
                }
            }
            nk_combo_end(ctx);
        }
    }
    if (state->active_profile_id[0] != '\0' &&
        !kn_completed_lessons(&state->data, state->active_profile_id,
                              completed, &completed_total)) {
        set_data_message(state);
    }
    for (i = 0; i < state->data.lesson_count; i++) {
        KnLesson *lesson = &state->data.lessons[i];
        bool grade_matches = state->grade_filter < 0 ||
            strcmp(lesson->grade_band, grade_bands[state->grade_filter]) == 0;
        bool subject_matches = state->subject_filter == 0 ||
            strcmp(lesson->subject,
                   state->subjects[state->subject_filter - 1]) == 0;
        if (grade_matches && subject_matches) {
            matches[match_count++] = i;
        }
    }
    if (match_count == 0) {
        nk_layout_row_dynamic(ctx, 42.0f, 1);
        nk_label(ctx, "No lessons match those filters.", NK_TEXT_LEFT);
    }
    for (i = 0; i < match_count; i += 2) {
        size_t column;
        nk_layout_row_dynamic(ctx, 94.0f, 2);
        for (column = i; column < i + 2 && column < match_count; column++) {
            size_t lesson_index = matches[column];
            KnLesson *lesson = &state->data.lessons[lesson_index];
            char label[320];
            bool done = completed_contains(completed, completed_total, lesson->id);
            (void)snprintf(label, sizeof(label), "%s%s\n%s | %s | %s",
                           done ? "* " : "", lesson->title, lesson->subject,
                           lesson->grade_band, lesson->difficulty);
            if (nk_button_label(ctx, label)) {
                (void)start_lesson(state, lesson);
            }
        }
        if (i + 1 >= match_count) {
            nk_spacing(ctx, 1);
        }
    }
}

static void draw_quiz(struct nk_context *ctx, AppState *state)
{
    KnLesson *lesson = selected_lesson(state);
    const KnQuestion *question;
    size_t i;

    if (lesson == NULL || state->active_profile_id[0] == '\0') {
        nk_layout_row_dynamic(ctx, 38.0f, 1);
        nk_label(ctx, "Choose a learner and lesson before starting.", NK_TEXT_LEFT);
        return;
    }
    if (state->question_index >= state->lesson_content.question_count) {
        nk_layout_row_dynamic(ctx, 42.0f, 1);
        nk_labelf(ctx, NK_TEXT_LEFT, "Lesson finished! Score: %u of %u",
                  state->quiz_score, (unsigned)state->lesson_content.question_count);
        nk_layout_row_dynamic(ctx, 38.0f, 1);
        nk_label(ctx, state->quiz_saved ? "Your progress is saved." :
                 "Progress could not be saved.", NK_TEXT_LEFT);
        nk_layout_row_dynamic(ctx, 48.0f, 2);
        if (nk_button_label(ctx, "Back to lessons")) state->page = PAGE_LESSONS;
        if (nk_button_label(ctx, "View progress")) state->page = PAGE_HOME;
        return;
    }
    question = &state->lesson_content.questions[state->question_index];
    nk_layout_row_dynamic(ctx, 36.0f, 1);
    nk_labelf(ctx, NK_TEXT_LEFT, "%s  |  %s  |  %s",
              lesson->title, lesson->subject, lesson->grade_band);
    nk_layout_row_dynamic(ctx, 30.0f, 1);
    nk_labelf(ctx, NK_TEXT_LEFT, "Question %u of %u",
              (unsigned)(state->question_index + 1),
              (unsigned)state->lesson_content.question_count);
    nk_layout_row_dynamic(ctx, 76.0f, 1);
    nk_label_wrap(ctx, question->prompt);

    for (i = 0; i < question->answer_count; i++) {
        char answer[256];
        (void)snprintf(answer, sizeof(answer), "%s %s",
                       state->selected_answer == (int)i ? "[selected]" : " ",
                       question->answers[i]);
        nk_layout_row_dynamic(ctx, 52.0f, 1);
        if (!state->answered && nk_button_label(ctx, answer)) {
            state->selected_answer = (int)i;
        } else if (state->answered) {
            nk_label(ctx, answer, NK_TEXT_LEFT);
        }
    }
    if (!state->answered) {
        nk_layout_row_dynamic(ctx, 48.0f, 2);
        if (nk_button_label(ctx, "Check my answer")) check_answer(state);
        if (nk_button_label(ctx, "Leave lesson")) state->page = PAGE_LESSONS;
        if (state->selected_answer < 0) {
            nk_layout_row_dynamic(ctx, 26.0f, 1);
            nk_label(ctx, "Choose an answer first.", NK_TEXT_LEFT);
        }
    } else {
        bool correct = strcmp(question->answers[state->selected_answer],
                              question->correct_answer) == 0;
        nk_layout_row_dynamic(ctx, 34.0f, 1);
        nk_label(ctx, correct ? "You got it right!" : "Good try! Keep learning!",
                 NK_TEXT_LEFT);
        nk_layout_row_dynamic(ctx, 58.0f, 1);
        nk_label_wrap(ctx, question->explanation);
        nk_layout_row_dynamic(ctx, 48.0f, 2);
        if (nk_button_label(ctx, "Next question")) next_question(state);
        if (nk_button_label(ctx, "Leave lesson")) state->page = PAGE_LESSONS;
    }
}

static void draw_profile_form(struct nk_context *ctx, AppState *state)
{
    const char *selected_grade = grade_bands[state->grade_index];
    size_t i;

    nk_layout_row_dynamic(ctx, 34.0f, 1);
    nk_label(ctx, state->editing_profile ? "Edit learner profile" :
             "Create a learner profile", NK_TEXT_LEFT);
    nk_layout_row_dynamic(ctx, 28.0f, 1);
    nk_label(ctx, "Learner name", NK_TEXT_LEFT);
    nk_layout_row_dynamic(ctx, 42.0f, 1);
    (void)nk_edit_string_zero_terminated(ctx, NK_EDIT_FIELD,
        state->learner_name, (int)sizeof(state->learner_name), nk_filter_default);
    nk_layout_row_dynamic(ctx, 28.0f, 1);
    nk_label(ctx, "Grade band", NK_TEXT_LEFT);
    nk_layout_row_dynamic(ctx, 38.0f, 1);
    if (nk_combo_begin_label(ctx, selected_grade, nk_vec2(240.0f, 250.0f))) {
        nk_layout_row_dynamic(ctx, 32.0f, 1);
        for (i = 0; i < GRADE_COUNT; i++) {
            if (nk_combo_item_label(ctx, grade_bands[i], NK_TEXT_LEFT)) {
                state->grade_index = (int)i;
            }
        }
        nk_combo_end(ctx);
    }
    nk_layout_row_dynamic(ctx, 46.0f, 2);
    if (nk_button_label(ctx, state->editing_profile ? "Save changes" : "Create learner")) {
        create_or_update_profile(state);
    }
    if (nk_button_label(ctx, "Cancel")) {
        state->editing_profile = false;
        state->profile_form_open = false;
        state->learner_name[0] = '\0';
    }
}

static void begin_profile_edit(AppState *state, size_t index)
{
    if (index >= state->profile_count) return;
    state->selected_profile = index;
    state->profile_form_open = true;
    state->editing_profile = true;
    (void)snprintf(state->learner_name, sizeof(state->learner_name), "%s",
                   state->profiles[index].name);
    for (int i = 0; i < GRADE_COUNT; i++) {
        if (strcmp(grade_bands[i], state->profiles[index].grade_band) == 0) {
            state->grade_index = i;
            break;
        }
    }
}

static void draw_profiles(struct nk_context *ctx, AppState *state)
{
    size_t i;
    if (state->profile_form_open || state->profile_count == 0) {
        draw_profile_form(ctx, state);
    } else {
        nk_layout_row_dynamic(ctx, 34.0f, 1);
        nk_label(ctx, "Learners on this device", NK_TEXT_LEFT);
        for (i = 0; i < state->profile_count; i++) {
            char label[220];
            (void)snprintf(label, sizeof(label), "%s%s  |  %s",
                strcmp(state->profiles[i].id, state->active_profile_id) == 0
                    ? "* " : "",
                state->profiles[i].name, state->profiles[i].grade_band);
            nk_layout_row_dynamic(ctx, 42.0f, 1);
            if (nk_button_label(ctx, label)) {
                state->selected_profile = i;
            }
        }
        nk_layout_row_dynamic(ctx, 46.0f, 3);
        if (nk_button_label(ctx, "Use selected") &&
            state->selected_profile < state->profile_count) {
            set_active_profile(state, &state->profiles[state->selected_profile]);
        }
        if (nk_button_label(ctx, "Add learner")) {
            state->editing_profile = false;
            state->profile_form_open = true;
            state->learner_name[0] = '\0';
            state->grade_index = 0;
            state->selected_profile = state->profile_count;
        }
        if (nk_button_label(ctx, "Edit selected")) {
            begin_profile_edit(state, state->selected_profile);
        }
        nk_layout_row_dynamic(ctx, 44.0f, 2);
        if (nk_button_label(ctx, state->confirm_delete ?
                            "Confirm delete profile" : "Delete selected")) {
            toggle_delete_profile(state);
        }
        if (state->confirm_delete && nk_button_label(ctx, "Cancel delete")) {
            state->confirm_delete = false;
        } else if (!state->confirm_delete) {
            nk_spacing(ctx, 1);
        }
    }
}

static void draw_parents(struct nk_context *ctx, AppState *state)
{
    int minutes;
    size_t i;
    nk_bool enabled;
    if (state->active_profile_id[0] == '\0') {
        nk_layout_row_dynamic(ctx, 36.0f, 1);
        nk_label(ctx, "Choose a learner profile first.", NK_TEXT_LEFT);
        return;
    }
    nk_layout_row_dynamic(ctx, 34.0f, 1);
    nk_label(ctx, "Screen-time policy for this learner", NK_TEXT_LEFT);
    nk_layout_row_dynamic(ctx, 34.0f, 1);
    enabled = state->policy.enabled ? nk_true : nk_false;
    if (nk_checkbox_label(ctx, "Enable a daily screen-time limit", &enabled)) {
        state->policy.enabled = enabled != nk_false;
    }
    minutes = state->policy.has_daily_limit
        ? (int)state->policy.daily_limit_minutes : 45;
    nk_layout_row_dynamic(ctx, 38.0f, 1);
    (void)nk_property_int(ctx, "Minutes per day", 0, &minutes, 1440, 5, 1.0f);
    nk_layout_row_dynamic(ctx, 44.0f, 1);
    if (nk_button_label(ctx, "Save screen-time policy")) {
        state->policy.daily_limit_minutes = (unsigned)minutes;
        state->policy.has_daily_limit = state->policy.enabled;
        if (!kn_set_policy(&state->data, state->active_profile_id, &state->policy)) {
            set_data_message(state);
        } else {
            set_message(state, "Screen-time policy saved.", false);
        }
    }
    nk_layout_row_dynamic(ctx, 30.0f, 1);
    nk_labelf(ctx, NK_TEXT_LEFT, "Used today: %u minutes%s",
        state->policy.used_today_seconds / 60U,
        state->policy.enabled && state->policy.has_daily_limit
            ? " (limit applies when starting lessons)" : "");
    nk_layout_row_dynamic(ctx, 34.0f, 1);
    nk_label(ctx, "Recent activity", NK_TEXT_LEFT);
    for (i = 0; i < state->activity_count && i < 7; i++) {
        nk_layout_row_dynamic(ctx, 26.0f, 1);
        nk_labelf(ctx, NK_TEXT_LEFT, "%s  |  %s  |  %u sec",
                  state->activity[i].occurred_at,
                  state->activity[i].event_type,
                  state->activity[i].duration_seconds);
    }
}

static void draw_games(struct nk_context *ctx)
{
    nk_layout_row_dynamic(ctx, 38.0f, 1);
    nk_label(ctx, "Game library", NK_TEXT_LEFT);
    nk_layout_row_dynamic(ctx, 60.0f, 1);
    nk_label_wrap(ctx, "The game registry is ready. No game modules are registered yet.");
}

static void draw_settings(struct nk_context *ctx, AppState *state)
{
    nk_bool large_text = state->large_text;
    nk_bool reduce_motion = state->reduce_motion;
    nk_bool learner_large_text;

    nk_layout_row_dynamic(ctx, 34.0f, 1);
    nk_label(ctx, "Preferences are stored on this device.", NK_TEXT_LEFT);
    nk_layout_row_dynamic(ctx, 34.0f, 1);
    if (nk_checkbox_label(ctx, "Use larger text preference", &large_text)) {
        state->large_text = large_text != 0;
        save_system_bool(state, "large_text", state->large_text);
        if (!state->profile_large_text_override) {
            state->learner_large_text = state->large_text;
        }
    }
    nk_layout_row_dynamic(ctx, 34.0f, 1);
    if (nk_checkbox_label(ctx, "Reduce motion preference", &reduce_motion)) {
        state->reduce_motion = reduce_motion != 0;
        save_system_bool(state, "reduce_motion", state->reduce_motion);
    }
    nk_layout_row_dynamic(ctx, 34.0f, 1);
    if (state->active_profile_id[0] == '\0') {
        nk_label(ctx, "Select a learner to edit learner-specific preferences.",
                 NK_TEXT_LEFT);
    } else {
        learner_large_text = state->learner_large_text ? nk_true : nk_false;
        if (nk_checkbox_label(ctx, "Use larger text for this learner",
                              &learner_large_text)) {
            state->learner_large_text = learner_large_text != nk_false;
            state->profile_large_text_override = true;
            if (!kn_set_profile_setting(&state->data, state->active_profile_id,
                                        "large_text",
                                        state->learner_large_text ? "true" : "false")) {
                set_data_message(state);
            } else {
                set_message(state, "Learner preference saved.", false);
            }
        }
    }
    nk_layout_row_dynamic(ctx, 40.0f, 1);
    nk_label_wrap(ctx, "Audio playback is not implemented in the C app yet. "
                       "The Python/Qt app still supports local audio.");
}

static void draw_message(struct nk_context *ctx, const AppState *state)
{
    if (state->message[0] == '\0') return;
    nk_layout_row_dynamic(ctx, 28.0f, 1);
    nk_label_colored(ctx, state->message, NK_TEXT_LEFT,
                     state->has_error ? rgb(255, 173, 151, 255)
                                      : rgb(176, 255, 190, 255));
}

static void draw_ui(struct nk_context *ctx, AppState *state, int width, int height)
{
    apply_font(ctx, state);
    if (nk_begin(ctx, "KIDNET  /  LEARN - PLAY - GROW",
                 nk_rect(18.0f, 18.0f, (float)width - 36.0f,
                         (float)height - 36.0f),
                 NK_WINDOW_BORDER | NK_WINDOW_TITLE | NK_WINDOW_NO_SCROLLBAR)) {
        draw_navigation(ctx, state);
        nk_layout_row_dynamic(ctx, 10.0f, 1);
        nk_spacing(ctx, 1);
        switch (state->page) {
        case PAGE_HOME: draw_home(ctx, state); break;
        case PAGE_LESSONS: draw_lessons(ctx, state); break;
        case PAGE_QUIZ: draw_quiz(ctx, state); break;
        case PAGE_PROFILES: draw_profiles(ctx, state); break;
        case PAGE_PARENTS: draw_parents(ctx, state); break;
        case PAGE_GAMES: draw_games(ctx); break;
        case PAGE_SETTINGS: draw_settings(ctx, state); break;
        }
        draw_message(ctx, state);
    }
    nk_end(ctx);
}

static void error_callback(int error_code, const char *description)
{
    (void)fprintf(stderr, "GLFW error %d: %s\n", error_code, description);
}

static void usage(const char *program)
{
    (void)fprintf(stderr,
        "Usage: %s [--data-dir PATH] [--content-dir PATH]\n", program);
}

static bool parse_arguments(int argc, char **argv, const char **data_dir,
                            const char **content_dir)
{
    int i;
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--data-dir") == 0 && i + 1 < argc) {
            *data_dir = argv[++i];
        } else if (strcmp(argv[i], "--content-dir") == 0 && i + 1 < argc) {
            *content_dir = argv[++i];
        } else if (strcmp(argv[i], "--help") == 0) {
            usage(argv[0]);
            return false;
        } else {
            usage(argv[0]);
            return false;
        }
    }
    return true;
}

int main(int argc, char **argv)
{
    AppState state;
    const char *data_dir = NULL;
    const char *content_dir = NULL;
    GLFWwindow *window;
    struct nk_context *ctx;
    struct nk_font_atlas *atlas;
    int exit_code = EXIT_SUCCESS;
    char content_candidate[1400];
    char current_dir[1024];

    if (!parse_arguments(argc, argv, &data_dir, &content_dir)) {
        return argc > 1 && strcmp(argv[1], "--help") == 0
            ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    if (content_dir == NULL) {
        if (getcwd(current_dir, sizeof(current_dir)) != NULL &&
            snprintf(content_candidate, sizeof(content_candidate),
                     "%s/content_samples", current_dir) < (int)sizeof(content_candidate) &&
            access(content_candidate, R_OK) == 0) {
            content_dir = content_candidate;
        } else if (getcwd(current_dir, sizeof(current_dir)) != NULL &&
                   snprintf(content_candidate, sizeof(content_candidate),
                            "%s/../../content_samples", current_dir) <
                            (int)sizeof(content_candidate) &&
                   access(content_candidate, R_OK) == 0) {
            content_dir = content_candidate;
        }
    }
    memset(&state, 0, sizeof(state));
    state.page = PAGE_HOME;
    state.selected_answer = -1;
    if (!kn_app_open(&state.data, data_dir, content_dir)) {
        (void)fprintf(stderr, "KidNet could not start: %s\n", state.data.error);
        kn_app_close(&state.data);
        return EXIT_FAILURE;
    }
    if (!refresh_profiles(&state) || !load_settings(&state)) {
        (void)fprintf(stderr, "KidNet could not load local data: %s\n",
                      state.data.error);
        kn_app_close(&state.data);
        return EXIT_FAILURE;
    }
    state.grade_filter = -1;
    load_subjects(&state);
    if (state.active_profile_id[0] == '\0' && state.profile_count > 0) {
        state.page = PAGE_PROFILES;
    } else if (state.profile_count == 0) {
        state.page = PAGE_PROFILES;
    }
    load_profile_large_text(&state);

    glfwSetErrorCallback(error_callback);
    if (!glfwInit()) {
        (void)fprintf(stderr, "Could not initialize GLFW.\n");
        kn_app_close(&state.data);
        return EXIT_FAILURE;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 2);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
    glfwWindowHint(GLFW_RESIZABLE, GLFW_TRUE);
    window = glfwCreateWindow(1024, 768, "KidNet Learning Clubhouse", NULL, NULL);
    if (window == NULL) {
        (void)fprintf(stderr, "Could not create the KidNet window.\n");
        glfwTerminate();
        kn_app_close(&state.data);
        return EXIT_FAILURE;
    }
    glfwSetWindowSizeLimits(window, 800, 600, GLFW_DONT_CARE, GLFW_DONT_CARE);
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);
    ctx = nk_glfw3_init(window, NK_GLFW3_INSTALL_CALLBACKS);
    nk_glfw3_font_stash_begin(&atlas);
    state.normal_font = nk_font_atlas_add_default(atlas, 17.0f, NULL);
    state.large_font = nk_font_atlas_add_default(atlas, 22.0f, NULL);
    atlas->default_font = state.normal_font;
    nk_glfw3_font_stash_end();
    set_theme(ctx);

    while (!glfwWindowShouldClose(window)) {
        int width;
        int height;
        glfwPollEvents();
        glfwGetWindowSize(window, &width, &height);
        nk_glfw3_new_frame();
        draw_ui(ctx, &state, width, height);
        glClearColor(0.20f, 0.75f, 0.83f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        nk_glfw3_render(NK_ANTI_ALIASING_ON);
        glfwSwapBuffers(window);
    }

    if (state.active_profile_id[0] != '\0' &&
        !kn_record_activity(&state.data, state.active_profile_id,
                            "session_ended", 0)) {
        (void)fprintf(stderr, "Could not record session end: %s\n", state.data.error);
        exit_code = EXIT_FAILURE;
    }
    nk_glfw3_shutdown();
    glfwDestroyWindow(window);
    glfwTerminate();
    kn_app_close(&state.data);
    return exit_code;
}
