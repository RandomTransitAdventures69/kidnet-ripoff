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

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

#define LESSON_COUNT 3
#define ANSWER_COUNT 3

typedef enum {
    PAGE_HOME,
    PAGE_LESSONS,
    PAGE_QUIZ,
    PAGE_PROGRESS
} Page;

typedef struct {
    const char *title;
    const char *subject;
    const char *grade_band;
    const char *question;
    const char *answers[ANSWER_COUNT];
    size_t correct_answer;
    unsigned attempts;
    unsigned best_score;
    bool completed;
} Lesson;

typedef struct {
    Page page;
    size_t selected_lesson;
    int selected_answer;
    bool answered;
    bool answer_was_correct;
    unsigned completed_count;
} AppState;

static Lesson lessons[LESSON_COUNT] = {
    {
        "Friendly fractions", "Math", "Grade 3",
        "Which fraction means one half?",
        {"1/3", "1/2", "2/3"}, 1, 0, 0, false
    },
    {
        "Animal homes", "Science", "Grade 2",
        "Where does a bird usually build its nest?",
        {"In a tree", "Underwater", "Inside a cave"}, 0, 0, 0, false
    },
    {
        "Word explorers", "Reading", "Grade 1",
        "Which word rhymes with sun?",
        {"Moon", "Fun", "Tree"}, 1, 0, 0, false
    }
};

static struct nk_color color(unsigned char red, unsigned char green,
                             unsigned char blue, unsigned char alpha)
{
    return nk_rgba(red, green, blue, alpha);
}

static void set_theme(struct nk_context *ctx)
{
    ctx->style.window.background = color(22, 45, 95, 255);
    ctx->style.window.border_color = color(255, 188, 56, 255);
    ctx->style.window.border = 5.0f;
    ctx->style.window.rounding = 16.0f;
    ctx->style.window.padding = nk_vec2(20.0f, 17.0f);
    ctx->style.window.spacing = nk_vec2(14.0f, 12.0f);
    ctx->style.window.header.normal.data.color = color(103, 57, 169, 255);
    ctx->style.window.header.hover.data.color = color(124, 72, 194, 255);
    ctx->style.window.header.active.data.color = color(124, 72, 194, 255);

    ctx->style.button.normal.data.color = color(255, 200, 67, 255);
    ctx->style.button.hover.data.color = color(188, 245, 113, 255);
    ctx->style.button.active.data.color = color(255, 139, 57, 255);
    ctx->style.button.border_color = color(255, 239, 158, 255);
    ctx->style.button.text_background = color(255, 200, 67, 255);
    ctx->style.button.text_normal = color(42, 39, 86, 255);
    ctx->style.button.text_hover = color(35, 48, 75, 255);
    ctx->style.button.text_active = color(42, 39, 86, 255);
    ctx->style.button.border = 2.0f;
    ctx->style.button.rounding = 12.0f;
    ctx->style.button.padding = nk_vec2(10.0f, 8.0f);
}

static void start_lesson(AppState *state, size_t lesson_index)
{
    state->selected_lesson = lesson_index;
    state->selected_answer = -1;
    state->answered = false;
    state->answer_was_correct = false;
    state->page = PAGE_QUIZ;
}

static void draw_navigation(struct nk_context *ctx, AppState *state)
{
    nk_layout_row_dynamic(ctx, 42.0f, 4);
    if (nk_button_label(ctx, "Clubhouse")) {
        state->page = PAGE_HOME;
    }
    if (nk_button_label(ctx, "Lesson shelf")) {
        state->page = PAGE_LESSONS;
    }
    if (nk_button_label(ctx, "My progress")) {
        state->page = PAGE_PROGRESS;
    }
    if (nk_button_label(ctx, "Quit KidNet")) {
        /* The main loop checks this window's close flag after drawing. */
        glfwSetWindowShouldClose(glfwGetCurrentContext(), GLFW_TRUE);
    }
}

static void draw_home(struct nk_context *ctx, AppState *state)
{
    size_t i;

    nk_layout_row_dynamic(ctx, 38.0f, 1);
    nk_label(ctx, "Welcome to the KidNet Learning Clubhouse!", NK_TEXT_LEFT);
    nk_layout_row_dynamic(ctx, 26.0f, 1);
    nk_label(ctx, "Pick a colorful doorway and discover something new.",
             NK_TEXT_LEFT);

    nk_layout_row_dynamic(ctx, 200.0f, LESSON_COUNT);
    for (i = 0; i < LESSON_COUNT; i++) {
        Lesson *lesson = &lessons[i];
        if (nk_group_begin(ctx, lesson->title,
                           NK_WINDOW_BORDER | NK_WINDOW_NO_SCROLLBAR)) {
            nk_layout_row_dynamic(ctx, 27.0f, 1);
            nk_label(ctx, lesson->subject, NK_TEXT_LEFT);
            nk_label(ctx, lesson->grade_band, NK_TEXT_LEFT);
            nk_layout_row_dynamic(ctx, 38.0f, 1);
            nk_label_wrap(ctx, lesson->question);
            nk_layout_row_dynamic(ctx, 42.0f, 1);
            if (nk_button_label(ctx, "Open lesson")) {
                start_lesson(state, i);
            }
            nk_group_end(ctx);
        }
    }

    nk_layout_row_dynamic(ctx, 34.0f, 1);
    nk_labelf(ctx, NK_TEXT_LEFT, "Lessons completed: %u of %u",
              state->completed_count, (unsigned)LESSON_COUNT);
}

static void draw_lesson_shelf(struct nk_context *ctx, AppState *state)
{
    size_t i;

    nk_layout_row_dynamic(ctx, 38.0f, 1);
    nk_label(ctx, "Choose a lesson", NK_TEXT_LEFT);
    for (i = 0; i < LESSON_COUNT; i++) {
        Lesson *lesson = &lessons[i];
        char label[160];
        (void)snprintf(label, sizeof(label), "%s  |  %s  |  %s%s",
                       lesson->title, lesson->subject, lesson->grade_band,
                       lesson->completed ? "  |  Done!" : "");
        nk_layout_row_dynamic(ctx, 58.0f, 1);
        if (nk_button_label(ctx, label)) {
            start_lesson(state, i);
        }
    }
}

static void draw_quiz(struct nk_context *ctx, AppState *state)
{
    Lesson *lesson = &lessons[state->selected_lesson];
    size_t i;

    nk_layout_row_dynamic(ctx, 36.0f, 1);
    nk_label(ctx, lesson->title, NK_TEXT_LEFT);
    nk_layout_row_dynamic(ctx, 28.0f, 1);
    nk_label(ctx, lesson->question, NK_TEXT_LEFT);

    for (i = 0; i < ANSWER_COUNT; i++) {
        char label[128];
        (void)snprintf(label, sizeof(label), "%s %s",
                       state->selected_answer == (int)i ? "[x]" : "[ ]",
                       lesson->answers[i]);
        nk_layout_row_dynamic(ctx, 52.0f, 1);
        if (!state->answered && nk_button_label(ctx, label)) {
            state->selected_answer = (int)i;
        } else if (state->answered) {
            nk_label(ctx, label, NK_TEXT_LEFT);
        }
    }

    nk_layout_row_dynamic(ctx, 48.0f, 2);
    if (!state->answered) {
        if (nk_button_label(ctx, "Check my answer") &&
            state->selected_answer >= 0) {
            state->answer_was_correct =
                (size_t)state->selected_answer == lesson->correct_answer;
            lesson->attempts++;
            if (state->answer_was_correct) {
                lesson->best_score = 1;
            }
            if (!lesson->completed) {
                lesson->completed = true;
                state->completed_count++;
            }
            state->answered = true;
        }
    } else if (nk_button_label(ctx, "Try another lesson")) {
        state->page = PAGE_LESSONS;
    }
    if (nk_button_label(ctx, "Back to lesson shelf")) {
        state->page = PAGE_LESSONS;
    }

    if (state->answered) {
        nk_layout_row_dynamic(ctx, 38.0f, 1);
        if (state->answer_was_correct) {
            nk_label(ctx, "Terrific! You got it right.", NK_TEXT_LEFT);
        } else {
            nk_labelf(ctx, NK_TEXT_LEFT, "Nice try! The answer is %s.",
                      lesson->answers[lesson->correct_answer]);
        }
    } else if (state->selected_answer < 0) {
        nk_layout_row_dynamic(ctx, 28.0f, 1);
        nk_label(ctx, "Tap an answer, then check it.", NK_TEXT_LEFT);
    }
}

static void draw_progress(struct nk_context *ctx, const AppState *state)
{
    size_t i;

    nk_layout_row_dynamic(ctx, 38.0f, 1);
    nk_label(ctx, "Your learning scrapbook", NK_TEXT_LEFT);
    for (i = 0; i < LESSON_COUNT; i++) {
        const Lesson *lesson = &lessons[i];
        nk_layout_row_dynamic(ctx, 38.0f, 1);
        nk_labelf(ctx, NK_TEXT_LEFT, "%s  -  %s  -  tries: %u  -  best: %u/1",
                  lesson->title, lesson->completed ? "Complete" : "Not started",
                  lesson->attempts, lesson->best_score);
    }
    nk_layout_row_dynamic(ctx, 38.0f, 1);
    nk_labelf(ctx, NK_TEXT_LEFT, "You have finished %u out of %u lessons.",
              state->completed_count, (unsigned)LESSON_COUNT);
    nk_layout_row_dynamic(ctx, 28.0f, 1);
    nk_label(ctx, "This prototype keeps progress only until you close it.",
             NK_TEXT_LEFT);
}

static void draw_ui(struct nk_context *ctx, AppState *state, int width, int height)
{
    if (nk_begin(ctx, "KIDNET  /  LEARN - PLAY - GROW",
                 nk_rect(18.0f, 18.0f, (float)width - 36.0f,
                         (float)height - 36.0f),
                 NK_WINDOW_BORDER | NK_WINDOW_TITLE | NK_WINDOW_NO_SCROLLBAR)) {
        draw_navigation(ctx, state);
        nk_layout_row_dynamic(ctx, 10.0f, 1);
        nk_spacing(ctx, 1);
        switch (state->page) {
        case PAGE_HOME:
            draw_home(ctx, state);
            break;
        case PAGE_LESSONS:
            draw_lesson_shelf(ctx, state);
            break;
        case PAGE_QUIZ:
            draw_quiz(ctx, state);
            break;
        case PAGE_PROGRESS:
            draw_progress(ctx, state);
            break;
        }
    }
    nk_end(ctx);
}

static void glfw_error_callback(int error_code, const char *description)
{
    (void)fprintf(stderr, "GLFW error %d: %s\n", error_code, description);
}

int main(void)
{
    GLFWwindow *window;
    struct nk_context *ctx;
    struct nk_font_atlas *atlas;
    AppState state = {PAGE_HOME, 0, -1, false, false, 0};

    glfwSetErrorCallback(glfw_error_callback);
    if (!glfwInit()) {
        (void)fprintf(stderr, "Could not initialize GLFW.\n");
        return EXIT_FAILURE;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 2);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
    glfwWindowHint(GLFW_RESIZABLE, GLFW_TRUE);
    window = glfwCreateWindow(1024, 768, "KidNet Learning Clubhouse",
                              NULL, NULL);
    if (window == NULL) {
        (void)fprintf(stderr, "Could not create the KidNet window.\n");
        glfwTerminate();
        return EXIT_FAILURE;
    }
    glfwSetWindowSizeLimits(window, 800, 600, GLFW_DONT_CARE, GLFW_DONT_CARE);
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    ctx = nk_glfw3_init(window, NK_GLFW3_INSTALL_CALLBACKS);
    if (ctx == NULL) {
        (void)fprintf(stderr, "Could not initialize the Nuklear UI.\n");
        glfwDestroyWindow(window);
        glfwTerminate();
        return EXIT_FAILURE;
    }
    nk_glfw3_font_stash_begin(&atlas);
    atlas->default_font = nk_font_atlas_add_default(atlas, 17.0f, NULL);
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

    nk_glfw3_shutdown();
    glfwDestroyWindow(window);
    glfwTerminate();
    return EXIT_SUCCESS;
}
