#include "ui.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio.h"
#include "games.h"
#include "net.h"
#include "parent.h"
#include "profile.h"
#include "progress.h"

typedef enum {
    KN_PAGE_HOME = 0,
    KN_PAGE_LESSONS,
    KN_PAGE_PROFILES,
    KN_PAGE_PARENTS,
    KN_PAGE_GAMES,
    KN_PAGE_SETTINGS,
    KN_PAGE_QUIZ,
    KN_PAGE_COUNT
} KnPage;

typedef struct {
    GtkWidget *row;
    GtkWidget *label;
    char id[KN_MAX_ID];
    char secondary[KN_MAX_ID];
} KnRowRef;

typedef struct {
    KnApp *app;
    GtkApplication *gtk_app;
    GtkWindow *window;

    GtkWidget *root_stack;
    GtkWidget *content_stack;
    GtkWidget *status_label;
    GtkWidget *profile_label;
    GtkWidget *nav_buttons[KN_PAGE_COUNT];

    /* Home */
    GtkWidget *home_greeting;
    GtkWidget *home_summary;
    GtkWidget *home_resume_button;

    /* Lessons */
    GtkWidget *lessons_grade_combo;
    GtkWidget *lessons_subject_combo;
    GtkWidget *lessons_list;
    GtkWidget *lessons_status;

    /* Quiz */
    GtkWidget *quiz_title;
    GtkWidget *quiz_subtitle;
    GtkWidget *quiz_questions_box;
    GtkWidget *quiz_result;
    const KnTemplate *quiz_template;
    const KnLesson *quiz_lesson;
    GPtrArray *quiz_option_groups; /* GPtrArray of GPtrArray of GtkCheckButton* */
    int64_t quiz_started_epoch;

    /* Profiles */
    GtkWidget *profiles_list;
    GtkWidget *profile_name_entry;
    GtkWidget *profile_grade_combo;
    GtkWidget *profiles_status;

    /* Parents */
    GtkWidget *parent_limit_spin;
    GtkWidget *parent_enabled_check;
    GtkWidget *parent_status_label;
    GtkWidget *parent_activity_list;
    GtkWidget *parents_status;

    /* Settings */
    GtkWidget *settings_audio_check;
    GtkWidget *settings_large_text_check;
    GtkWidget *settings_reduce_motion_check;
    GtkWidget *settings_learner_large_text_check;
    GtkWidget *settings_music_entry;
    GtkWidget *settings_status;
    GtkWidget *settings_import_entry;
    GtkWidget *settings_import_status;

    /* Onboarding */
    GtkWidget *onboard_name_entry;
    GtkWidget *onboard_grade_combo;
    GtkWidget *onboard_status;

    KnPage current_page;
} KnUi;

static void kn_ui_show_page(KnUi *ui, KnPage page);
static void kn_ui_refresh_all(KnUi *ui);
static void kn_ui_refresh_home(KnUi *ui);
static void kn_ui_refresh_lessons(KnUi *ui);
static void kn_ui_refresh_profiles(KnUi *ui);
static void kn_ui_refresh_parents(KnUi *ui);
static void kn_ui_refresh_settings(KnUi *ui);
static void kn_ui_refresh_profile_label(KnUi *ui);
static void kn_ui_set_status(KnUi *ui, const char *msg);
static void kn_ui_load_css(void);
static void kn_ui_open_lesson(KnUi *ui, const char *template_id, const char *lesson_id);
static void kn_ui_apply_large_text(KnUi *ui);


static void kn_ui_set_status(KnUi *ui, const char *msg) {
    if (ui != NULL && ui->status_label != NULL) {
        gtk_label_set_text(GTK_LABEL(ui->status_label), msg != NULL ? msg : "");
    }
}

static const char *kn_grade_at_index(int index) {
    const char *const *bands = kn_grade_bands();
    if (index < 0 || index >= KN_GRADE_COUNT) {
        return bands[0];
    }
    return bands[index];
}


static GtkWidget *kn_make_grade_dropdown(void) {
    GtkStringList *list = gtk_string_list_new(NULL);
    GtkWidget *dropdown;
    int i;
    for (i = 0; i < KN_GRADE_COUNT; i++) {
        gtk_string_list_append(list, kn_grade_at_index(i));
    }
    dropdown = gtk_drop_down_new(G_LIST_MODEL(list), NULL);
    g_object_unref(list);
    return dropdown;
}

static void kn_clear_list_box(GtkWidget *list_box) {
    GtkWidget *child;
    while ((child = gtk_widget_get_first_child(list_box)) != NULL) {
        gtk_list_box_remove(GTK_LIST_BOX(list_box), child);
    }
}

static const char *kn_list_box_selected_id(GtkWidget *list_box) {
    GtkListBoxRow *row = gtk_list_box_get_selected_row(GTK_LIST_BOX(list_box));
    if (row == NULL) {
        return NULL;
    }
    return (const char *)g_object_get_data(G_OBJECT(row), "kn-id");
}

static const char *kn_list_box_selected_secondary(GtkWidget *list_box) {
    GtkListBoxRow *row = gtk_list_box_get_selected_row(GTK_LIST_BOX(list_box));
    if (row == NULL) {
        return NULL;
    }
    return (const char *)g_object_get_data(G_OBJECT(row), "kn-secondary");
}

static void kn_ui_save_settings(KnUi *ui) {
    KnError err;
    if (!kn_settings_save(ui->app->paths.settings_path, &ui->app->settings, &err)) {
        kn_ui_set_status(ui, err.message);
    }
}

static bool kn_ui_has_active_profile(KnUi *ui) {
    return ui->app->active_profile_id[0] != '\0';
}

static bool kn_ui_get_active_profile(KnUi *ui, KnProfile *out) {
    KnError err;
    if (!kn_ui_has_active_profile(ui)) {
        return false;
    }
    return kn_profile_get(&ui->app->db, ui->app->active_profile_id, out, &err);
}

static void kn_ui_refresh_profile_label(KnUi *ui) {
    KnProfile profile;
    char text[256];
    if (kn_ui_get_active_profile(ui, &profile)) {
        (void)kn_snprintf(text, sizeof(text), "Learner: %s  •  %s", profile.name, profile.grade_band);
        gtk_label_set_text(GTK_LABEL(ui->profile_label), text);
    } else {
        gtk_label_set_text(GTK_LABEL(ui->profile_label), "Learner: not selected");
    }
}

static void kn_ui_refresh_home(KnUi *ui) {
    KnProfile profile;
    char summary[256];
    size_t completed_count = 0U;
    KnError err;
    if (kn_ui_get_active_profile(ui, &profile)) {
        char ids[256][KN_MAX_ID];
        char greeting[256];
        (void)kn_snprintf(greeting, sizeof(greeting), "Hi, %s!", profile.name);
        gtk_label_set_text(GTK_LABEL(ui->home_greeting), greeting);
        if (kn_progress_completed(&ui->app->db, profile.id, ids, 256, &completed_count, &err)) {
            (void)kn_snprintf(summary, sizeof(summary), "Lessons completed: %zu", completed_count);
        } else {
            (void)kn_snprintf(summary, sizeof(summary), "Lessons completed: unavailable");
        }
        gtk_label_set_text(GTK_LABEL(ui->home_summary), summary);
        gtk_widget_set_sensitive(ui->home_resume_button, ui->app->content.count > 0U);
    } else {
        gtk_label_set_text(GTK_LABEL(ui->home_greeting), "Welcome to KidNet!");
        gtk_label_set_text(GTK_LABEL(ui->home_summary), "Create a learner profile to start learning.");
        gtk_widget_set_sensitive(ui->home_resume_button, FALSE);
    }
}

static void kn_ui_add_lesson_row(KnUi *ui, const KnTemplate *tpl, const KnLesson *lesson, bool completed) {
    char line[512];
    GtkWidget *row = gtk_list_box_row_new();
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    GtkWidget *title;
    GtkWidget *meta;
    (void)kn_snprintf(line, sizeof(line), "%s  %s", completed ? "✓" : "○", lesson->title);
    title = gtk_label_new(line);
    gtk_widget_set_halign(title, GTK_ALIGN_START);
    gtk_label_set_wrap(GTK_LABEL(title), TRUE);
    gtk_widget_add_css_class(title, "lesson-title");
    (void)kn_snprintf(line, sizeof(line), "%s  •  %s  •  %s", tpl->subject, tpl->grade_band, lesson->difficulty);
    meta = gtk_label_new(line);
    gtk_widget_set_halign(meta, GTK_ALIGN_START);
    gtk_label_set_wrap(GTK_LABEL(meta), TRUE);
    gtk_widget_add_css_class(meta, "muted");
    gtk_box_append(GTK_BOX(box), title);
    gtk_box_append(GTK_BOX(box), meta);
    gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), box);
    g_object_set_data_full(G_OBJECT(row), "kn-id", g_strdup(tpl->template_id), g_free);
    g_object_set_data_full(G_OBJECT(row), "kn-secondary", g_strdup(lesson->id), g_free);
    gtk_list_box_append(GTK_LIST_BOX(ui->lessons_list), row);
}

static void kn_ui_refresh_lessons(KnUi *ui) {
    guint grade_sel;
    guint subject_sel;
    const char *grade_filter = NULL;
    const char *subject_filter = NULL;
    size_t i;
    size_t shown = 0U;
    KnProfile profile;
    bool have_profile = kn_ui_get_active_profile(ui, &profile);

    kn_clear_list_box(ui->lessons_list);

    grade_sel = gtk_drop_down_get_selected(GTK_DROP_DOWN(ui->lessons_grade_combo));
    subject_sel = gtk_drop_down_get_selected(GTK_DROP_DOWN(ui->lessons_subject_combo));
    if (grade_sel != GTK_INVALID_LIST_POSITION && grade_sel > 0U) {
        grade_filter = kn_grade_at_index((int)grade_sel - 1);
    }
    if (subject_sel != GTK_INVALID_LIST_POSITION && subject_sel > 0U) {
        GListModel *m = gtk_drop_down_get_model(GTK_DROP_DOWN(ui->lessons_subject_combo));
        subject_filter = gtk_string_list_get_string(GTK_STRING_LIST(m), subject_sel);
    }

    for (i = 0U; i < ui->app->content.count; i++) {
        const KnTemplate *tpl = &ui->app->content.items[i];
        size_t j;
        if (grade_filter != NULL && !kn_streq(tpl->grade_band, grade_filter)) {
            continue;
        }
        if (subject_filter != NULL && !kn_streq(tpl->subject, subject_filter)) {
            continue;
        }
        for (j = 0U; j < tpl->lesson_count; j++) {
            bool completed = false;
            KnError err;
            if (have_profile) {
                (void)kn_progress_is_completed(&ui->app->db, profile.id, tpl->lessons[j].id, &completed, &err);
            }
            kn_ui_add_lesson_row(ui, tpl, &tpl->lessons[j], completed);
            shown++;
        }
    }

    if (shown == 0U) {
        gtk_label_set_text(GTK_LABEL(ui->lessons_status), "No lessons match this filter.");
    } else {
        char msg[128];
        (void)kn_snprintf(msg, sizeof(msg), "%zu lesson(s) available.", shown);
        gtk_label_set_text(GTK_LABEL(ui->lessons_status), msg);
    }
}

static void kn_ui_rebuild_subject_filter(KnUi *ui) {
    GtkStringList *list = gtk_string_list_new(NULL);
    size_t i;
    gtk_string_list_append(list, "All subjects");
    for (i = 0U; i < ui->app->content.count; i++) {
        const char *subject = ui->app->content.items[i].subject;
        gboolean exists = FALSE;
        guint n = g_list_model_get_n_items(G_LIST_MODEL(list));
        guint k;
        for (k = 0; k < n; k++) {
            const char *s = gtk_string_list_get_string(list, k);
            if (s != NULL && strcmp(s, subject) == 0) {
                exists = TRUE;
                break;
            }
        }
        if (!exists) {
            gtk_string_list_append(list, subject);
        }
    }
    gtk_drop_down_set_model(GTK_DROP_DOWN(ui->lessons_subject_combo), G_LIST_MODEL(list));
    g_object_unref(list);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(ui->lessons_subject_combo), 0);
}

static void kn_ui_on_nav(G_GNUC_UNUSED GtkButton *button, gpointer user_data) {
    KnUi *ui = (KnUi *)user_data;
    const char *page = (const char *)g_object_get_data(G_OBJECT(button), "kn-page");
    if (page == NULL) return;
    if (strcmp(page, "home") == 0) kn_ui_show_page(ui, KN_PAGE_HOME);
    else if (strcmp(page, "lessons") == 0) kn_ui_show_page(ui, KN_PAGE_LESSONS);
    else if (strcmp(page, "profiles") == 0) kn_ui_show_page(ui, KN_PAGE_PROFILES);
    else if (strcmp(page, "parents") == 0) kn_ui_show_page(ui, KN_PAGE_PARENTS);
    else if (strcmp(page, "games") == 0) kn_ui_show_page(ui, KN_PAGE_GAMES);
    else if (strcmp(page, "settings") == 0) kn_ui_show_page(ui, KN_PAGE_SETTINGS);
}

static void kn_ui_show_page(KnUi *ui, KnPage page) {
    const char *name = "home";
    if (page == KN_PAGE_LESSONS) name = "lessons";
    else if (page == KN_PAGE_PROFILES) name = "profiles";
    else if (page == KN_PAGE_PARENTS) name = "parents";
    else if (page == KN_PAGE_GAMES) name = "games";
    else if (page == KN_PAGE_SETTINGS) name = "settings";
    else if (page == KN_PAGE_QUIZ) name = "quiz";

    if (!kn_ui_has_active_profile(ui) && page != KN_PAGE_PROFILES && page != KN_PAGE_SETTINGS) {
        /* allow profiles/settings, but guide to profiles */
        name = "profiles";
        page = KN_PAGE_PROFILES;
        kn_ui_set_status(ui, "Choose or create a learner profile to continue.");
    }

    ui->current_page = page;
    gtk_stack_set_visible_child_name(GTK_STACK(ui->content_stack), name);

    if (page == KN_PAGE_HOME) kn_ui_refresh_home(ui);
    else if (page == KN_PAGE_LESSONS) kn_ui_refresh_lessons(ui);
    else if (page == KN_PAGE_PROFILES) kn_ui_refresh_profiles(ui);
    else if (page == KN_PAGE_PARENTS) kn_ui_refresh_parents(ui);
    else if (page == KN_PAGE_SETTINGS) kn_ui_refresh_settings(ui);
}

static void kn_ui_refresh_all(KnUi *ui) {
    kn_ui_refresh_profile_label(ui);
    kn_ui_refresh_home(ui);
    kn_ui_refresh_lessons(ui);
    kn_ui_refresh_profiles(ui);
    kn_ui_refresh_parents(ui);
    kn_ui_refresh_settings(ui);
}

static void kn_ui_select_profile_id(KnUi *ui, const char *profile_id) {
    KnError err;
    KnProfile p;
    if (profile_id == NULL || profile_id[0] == '\0') return;
    if (!kn_profile_get(&ui->app->db, profile_id, &p, &err)) {
        kn_ui_set_status(ui, err.message);
        return;
    }
    (void)kn_snprintf(ui->app->active_profile_id, sizeof(ui->app->active_profile_id), "%s", p.id);
    (void)kn_snprintf(ui->app->settings.active_profile_id, sizeof(ui->app->settings.active_profile_id), "%s", p.id);
    kn_ui_save_settings(ui);
    kn_ui_refresh_profile_label(ui);
    kn_ui_refresh_home(ui);
    kn_ui_refresh_lessons(ui);
    kn_ui_refresh_parents(ui);
    kn_ui_refresh_settings(ui);
    kn_ui_set_status(ui, "Active learner updated.");
}

static void kn_ui_refresh_profiles(KnUi *ui) {
    KnProfileList list;
    KnError err;
    size_t i;
    kn_clear_list_box(ui->profiles_list);
    if (!kn_profile_list(&ui->app->db, &list, &err)) {
        gtk_label_set_text(GTK_LABEL(ui->profiles_status), err.message);
        return;
    }
    for (i = 0U; i < list.count; i++) {
        char line[256];
        GtkWidget *row = gtk_list_box_row_new();
        GtkWidget *label;
        (void)kn_snprintf(line, sizeof(line), "%s  •  %s%s",
                          list.items[i].name,
                          list.items[i].grade_band,
                          (kn_streq(list.items[i].id, ui->app->active_profile_id) ? "  (active)" : ""));
        label = gtk_label_new(line);
        gtk_widget_set_halign(label, GTK_ALIGN_START);
        gtk_label_set_wrap(GTK_LABEL(label), TRUE);
        gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), label);
        g_object_set_data_full(G_OBJECT(row), "kn-id", g_strdup(list.items[i].id), g_free);
        gtk_list_box_append(GTK_LIST_BOX(ui->profiles_list), row);
        if (kn_streq(list.items[i].id, ui->app->active_profile_id)) {
            gtk_list_box_select_row(GTK_LIST_BOX(ui->profiles_list), GTK_LIST_BOX_ROW(row));
        }
    }
    if (list.count == 0U) {
        gtk_label_set_text(GTK_LABEL(ui->profiles_status), "No learner profiles yet. Add one to begin.");
    } else {
        char msg[128];
        (void)kn_snprintf(msg, sizeof(msg), "%zu profile(s) stored locally.", list.count);
        gtk_label_set_text(GTK_LABEL(ui->profiles_status), msg);
    }
}

static void kn_ui_on_profile_row_selected(G_GNUC_UNUSED GtkListBox *box, GtkListBoxRow *row, gpointer user_data) {
    KnUi *ui = (KnUi *)user_data;
    const char *id;
    KnProfile profile;
    KnError err;
    if (row == NULL) return;
    id = (const char *)g_object_get_data(G_OBJECT(row), "kn-id");
    if (id == NULL) return;
    if (kn_profile_get(&ui->app->db, id, &profile, &err)) {
        int idx = 0;
        int i;
        gtk_editable_set_text(GTK_EDITABLE(ui->profile_name_entry), profile.name);
        for (i = 0; i < KN_GRADE_COUNT; i++) {
            if (kn_streq(profile.grade_band, kn_grade_at_index(i))) { idx = i; break; }
        }
        gtk_drop_down_set_selected(GTK_DROP_DOWN(ui->profile_grade_combo), (guint)idx);
    }
}

static void kn_ui_on_profile_add(G_GNUC_UNUSED GtkButton *button, gpointer user_data) {
    KnUi *ui = (KnUi *)user_data;
    const char *name = gtk_editable_get_text(GTK_EDITABLE(ui->profile_name_entry));
    int grade_index = (int)gtk_drop_down_get_selected(GTK_DROP_DOWN(ui->profile_grade_combo));
    KnProfile created;
    KnError err;
    if (!kn_profile_create(&ui->app->db, name, kn_grade_at_index(grade_index), "{}", &created, &err)) {
        gtk_label_set_text(GTK_LABEL(ui->profiles_status), err.message);
        return;
    }
    gtk_editable_set_text(GTK_EDITABLE(ui->profile_name_entry), "");
    kn_ui_select_profile_id(ui, created.id);
    kn_ui_refresh_profiles(ui);
    kn_ui_set_status(ui, "Learner profile created.");
}

static void kn_ui_on_profile_use(G_GNUC_UNUSED GtkButton *button, gpointer user_data) {
    KnUi *ui = (KnUi *)user_data;
    const char *id = kn_list_box_selected_id(ui->profiles_list);
    if (id == NULL) {
        gtk_label_set_text(GTK_LABEL(ui->profiles_status), "Select a profile first.");
        return;
    }
    kn_ui_select_profile_id(ui, id);
}

static void kn_ui_on_profile_delete(G_GNUC_UNUSED GtkButton *button, gpointer user_data) {
    KnUi *ui = (KnUi *)user_data;
    const char *id = kn_list_box_selected_id(ui->profiles_list);
    KnError err;
    if (id == NULL) {
        gtk_label_set_text(GTK_LABEL(ui->profiles_status), "Select a profile to delete.");
        return;
    }
    if (!kn_profile_delete(&ui->app->db, id, &err)) {
        gtk_label_set_text(GTK_LABEL(ui->profiles_status), err.message);
        return;
    }
    if (kn_streq(ui->app->active_profile_id, id)) {
        ui->app->active_profile_id[0] = '\0';
        ui->app->settings.active_profile_id[0] = '\0';
        kn_ui_save_settings(ui);
    }
    kn_ui_refresh_all(ui);
    kn_ui_set_status(ui, "Profile deleted.");
}

static void kn_ui_on_profile_save_edit(G_GNUC_UNUSED GtkButton *button, gpointer user_data) {
    KnUi *ui = (KnUi *)user_data;
    const char *id = kn_list_box_selected_id(ui->profiles_list);
    const char *name = gtk_editable_get_text(GTK_EDITABLE(ui->profile_name_entry));
    int grade_index = (int)gtk_drop_down_get_selected(GTK_DROP_DOWN(ui->profile_grade_combo));
    KnProfile updated;
    KnError err;
    if (id == NULL) {
        gtk_label_set_text(GTK_LABEL(ui->profiles_status), "Select a profile to update.");
        return;
    }
    if (name == NULL || name[0] == '\0') {
        gtk_label_set_text(GTK_LABEL(ui->profiles_status), "Enter a name to update the selected profile.");
        return;
    }
    if (!kn_profile_update(&ui->app->db, id, name, kn_grade_at_index(grade_index), NULL, &updated, &err)) {
        gtk_label_set_text(GTK_LABEL(ui->profiles_status), err.message);
        return;
    }
    kn_ui_refresh_profiles(ui);
    kn_ui_refresh_profile_label(ui);
    kn_ui_set_status(ui, "Profile updated.");
}

static void kn_ui_on_lesson_row_activated(G_GNUC_UNUSED GtkListBox *box, GtkListBoxRow *row, gpointer user_data) {
    KnUi *ui = (KnUi *)user_data;
    const char *template_id = (const char *)g_object_get_data(G_OBJECT(row), "kn-id");
    const char *lesson_id = (const char *)g_object_get_data(G_OBJECT(row), "kn-secondary");
    if (template_id != NULL && lesson_id != NULL) {
        kn_ui_open_lesson(ui, template_id, lesson_id);
    }
}

static void kn_ui_on_open_lesson(G_GNUC_UNUSED GtkButton *button, gpointer user_data) {
    KnUi *ui = (KnUi *)user_data;
    const char *template_id = kn_list_box_selected_id(ui->lessons_list);
    const char *lesson_id = kn_list_box_selected_secondary(ui->lessons_list);
    if (template_id == NULL || lesson_id == NULL) {
        gtk_label_set_text(GTK_LABEL(ui->lessons_status), "Select a lesson to open.");
        return;
    }
    kn_ui_open_lesson(ui, template_id, lesson_id);
}

static void kn_ui_on_home_lessons(G_GNUC_UNUSED GtkButton *button, gpointer user_data) {
    kn_ui_show_page((KnUi *)user_data, KN_PAGE_LESSONS);
}
static void kn_ui_on_home_profiles(G_GNUC_UNUSED GtkButton *button, gpointer user_data) {
    kn_ui_show_page((KnUi *)user_data, KN_PAGE_PROFILES);
}
static void kn_ui_on_home_parents(G_GNUC_UNUSED GtkButton *button, gpointer user_data) {
    kn_ui_show_page((KnUi *)user_data, KN_PAGE_PARENTS);
}

static void kn_ui_free_quiz_groups(KnUi *ui) {
    if (ui->quiz_option_groups != NULL) {
        guint i;
        for (i = 0; i < ui->quiz_option_groups->len; i++) {
            GPtrArray *group = (GPtrArray *)g_ptr_array_index(ui->quiz_option_groups, i);
            g_ptr_array_unref(group);
        }
        g_ptr_array_unref(ui->quiz_option_groups);
        ui->quiz_option_groups = NULL;
    }
}

static void kn_ui_clear_quiz(KnUi *ui) {
    GtkWidget *child;
    while ((child = gtk_widget_get_first_child(ui->quiz_questions_box)) != NULL) {
        gtk_box_remove(GTK_BOX(ui->quiz_questions_box), child);
    }
    kn_ui_free_quiz_groups(ui);
}

static void kn_ui_open_lesson(KnUi *ui, const char *template_id, const char *lesson_id) {
    const KnTemplate *tpl = kn_content_find_template(&ui->app->content, template_id);
    const KnLesson *lesson;
    char subtitle[256];
    size_t i;
    KnError err;

    if (tpl == NULL) {
        kn_ui_set_status(ui, "Lesson template not found.");
        return;
    }
    lesson = kn_content_find_lesson(tpl, lesson_id);
    if (lesson == NULL) {
        kn_ui_set_status(ui, "Lesson not found.");
        return;
    }
    if (!kn_ui_has_active_profile(ui)) {
        kn_ui_set_status(ui, "Select a learner profile first.");
        kn_ui_show_page(ui, KN_PAGE_PROFILES);
        return;
    }

    ui->quiz_template = tpl;
    ui->quiz_lesson = lesson;
    (void)kn_snprintf(ui->app->active_template_id, sizeof(ui->app->active_template_id), "%s", tpl->template_id);
    (void)kn_snprintf(ui->app->active_lesson_id, sizeof(ui->app->active_lesson_id), "%s", lesson->id);
    ui->quiz_started_epoch = kn_utc_now_epoch();

    kn_ui_clear_quiz(ui);
    ui->quiz_option_groups = g_ptr_array_new();

    gtk_label_set_text(GTK_LABEL(ui->quiz_title), lesson->title);
    (void)kn_snprintf(subtitle, sizeof(subtitle), "%s  •  %s  •  %s", tpl->subject, tpl->grade_band, lesson->difficulty);
    gtk_label_set_text(GTK_LABEL(ui->quiz_subtitle), subtitle);
    gtk_label_set_text(GTK_LABEL(ui->quiz_result), "Choose an answer for each question, then press Check Answers.");

    for (i = 0U; i < lesson->question_count; i++) {
        const KnQuestion *q = &lesson->questions[i];
        GtkWidget *frame = gtk_frame_new(NULL);
        GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
        GtkWidget *prompt;
        char prompt_text[600];
        size_t a;
        GPtrArray *group = g_ptr_array_new();
        GtkCheckButton *first = NULL;

        gtk_widget_add_css_class(frame, "question-card");
        gtk_widget_set_margin_top(box, 10);
        gtk_widget_set_margin_bottom(box, 10);
        gtk_widget_set_margin_start(box, 10);
        gtk_widget_set_margin_end(box, 10);

        (void)kn_snprintf(prompt_text, sizeof(prompt_text), "%zu. %s", i + 1U, q->prompt);
        prompt = gtk_label_new(prompt_text);
        gtk_widget_set_halign(prompt, GTK_ALIGN_START);
        gtk_label_set_wrap(GTK_LABEL(prompt), TRUE);
        gtk_widget_add_css_class(prompt, "question-prompt");
        gtk_box_append(GTK_BOX(box), prompt);

        for (a = 0U; a < q->answer_count; a++) {
            GtkWidget *check = gtk_check_button_new_with_label(q->answers[a]);
            if (first == NULL) {
                first = GTK_CHECK_BUTTON(check);
            } else {
                gtk_check_button_set_group(GTK_CHECK_BUTTON(check), first);
            }
            gtk_box_append(GTK_BOX(box), check);
            g_ptr_array_add(group, check);
        }
        /* Store an empty feedback label as last element marker using object data on frame */
        {
            GtkWidget *feedback = gtk_label_new("");
            gtk_widget_set_halign(feedback, GTK_ALIGN_START);
            gtk_label_set_wrap(GTK_LABEL(feedback), TRUE);
            gtk_widget_add_css_class(feedback, "muted");
            gtk_box_append(GTK_BOX(box), feedback);
            g_object_set_data(G_OBJECT(frame), "kn-feedback", feedback);
        }

        g_ptr_array_add(ui->quiz_option_groups, group);
        gtk_frame_set_child(GTK_FRAME(frame), box);
        gtk_box_append(GTK_BOX(ui->quiz_questions_box), frame);
    }

    (void)kn_parent_record_activity(&ui->app->db, ui->app->active_profile_id, "lesson_started", 0, &err);
    gtk_stack_set_visible_child_name(GTK_STACK(ui->content_stack), "quiz");
    ui->current_page = KN_PAGE_QUIZ;
}

static void kn_ui_on_quiz_back(G_GNUC_UNUSED GtkButton *button, gpointer user_data) {
    KnUi *ui = (KnUi *)user_data;
    kn_ui_show_page(ui, KN_PAGE_LESSONS);
}

static void kn_ui_on_quiz_submit(G_GNUC_UNUSED GtkButton *button, gpointer user_data) {
    KnUi *ui = (KnUi *)user_data;
    size_t i;
    int correct = 0;
    int total = 0;
    KnError err;
    GtkWidget *child;
    size_t frame_index = 0U;

    if (ui->quiz_template == NULL || ui->quiz_lesson == NULL || ui->quiz_option_groups == NULL) {
        gtk_label_set_text(GTK_LABEL(ui->quiz_result), "No lesson is open.");
        return;
    }
    if (!kn_ui_has_active_profile(ui)) {
        gtk_label_set_text(GTK_LABEL(ui->quiz_result), "Select a learner profile first.");
        return;
    }

    total = (int)ui->quiz_lesson->question_count;
    /* Validate all answered */
    for (i = 0U; i < ui->quiz_lesson->question_count; i++) {
        GPtrArray *group = (GPtrArray *)g_ptr_array_index(ui->quiz_option_groups, i);
        gboolean any = FALSE;
        guint k;
        for (k = 0; k < group->len; k++) {
            GtkCheckButton *cb = GTK_CHECK_BUTTON(g_ptr_array_index(group, k));
            if (gtk_check_button_get_active(cb)) {
                any = TRUE;
                break;
            }
        }
        if (!any) {
            gtk_label_set_text(GTK_LABEL(ui->quiz_result), "Please answer every question before checking.");
            return;
        }
    }

    child = gtk_widget_get_first_child(ui->quiz_questions_box);
    while (child != NULL && frame_index < ui->quiz_lesson->question_count) {
        GtkWidget *feedback = GTK_WIDGET(g_object_get_data(G_OBJECT(child), "kn-feedback"));
        const KnQuestion *q = &ui->quiz_lesson->questions[frame_index];
        GPtrArray *group = (GPtrArray *)g_ptr_array_index(ui->quiz_option_groups, frame_index);
        guint k;
        const char *selected = NULL;
        for (k = 0; k < group->len; k++) {
            GtkCheckButton *cb = GTK_CHECK_BUTTON(g_ptr_array_index(group, k));
            if (gtk_check_button_get_active(cb)) {
                selected = gtk_check_button_get_label(cb);
                break;
            }
        }
        if (selected != NULL && strcmp(selected, q->correct_answer) == 0) {
            char msg[700];
            correct++;
            (void)kn_snprintf(msg, sizeof(msg), "Correct! %s", q->explanation);
            gtk_label_set_text(GTK_LABEL(feedback), msg);
        } else {
            char msg[700];
            (void)kn_snprintf(msg, sizeof(msg), "Not quite. Correct answer: %s. %s", q->correct_answer, q->explanation);
            gtk_label_set_text(GTK_LABEL(feedback), msg);
        }
        for (k = 0; k < group->len; k++) {
            gtk_widget_set_sensitive(GTK_WIDGET(g_ptr_array_index(group, k)), FALSE);
        }
        frame_index++;
        child = gtk_widget_get_next_sibling(child);
    }

    {
        KnAttempt attempt;
        int64_t elapsed = kn_utc_now_epoch() - ui->quiz_started_epoch;
        int duration = elapsed > 0 ? (int)elapsed : 0;
        char result[256];
        if (!kn_progress_record(&ui->app->db, ui->app->active_profile_id, ui->quiz_lesson->id,
                                (double)correct, (double)total, true, &attempt, &err)) {
            gtk_label_set_text(GTK_LABEL(ui->quiz_result), err.message);
            return;
        }
        (void)kn_parent_record_activity(&ui->app->db, ui->app->active_profile_id, "lesson_completed", duration, &err);
        (void)kn_snprintf(result, sizeof(result), "You got %d of %d correct. Progress saved.", correct, total);
        gtk_label_set_text(GTK_LABEL(ui->quiz_result), result);
        kn_ui_refresh_home(ui);
        kn_ui_refresh_lessons(ui);
        kn_ui_refresh_parents(ui);
    }
}

static void kn_ui_refresh_parents(KnUi *ui) {
    KnScreenTimePolicy policy;
    KnScreenTimeStatus status;
    KnActivityList activity;
    KnError err;
    size_t i;

    kn_clear_list_box(ui->parent_activity_list);
    if (!kn_ui_has_active_profile(ui)) {
        gtk_label_set_text(GTK_LABEL(ui->parent_status_label), "Select a learner profile to view grown-up controls.");
        gtk_label_set_text(GTK_LABEL(ui->parents_status), "");
        return;
    }
    if (!kn_parent_get_policy(&ui->app->db, ui->app->active_profile_id, &policy, &err)) {
        gtk_label_set_text(GTK_LABEL(ui->parents_status), err.message);
        return;
    }
    if (!kn_parent_status_today(&ui->app->db, ui->app->active_profile_id, &status, &err)) {
        gtk_label_set_text(GTK_LABEL(ui->parents_status), err.message);
        return;
    }

    gtk_check_button_set_active(GTK_CHECK_BUTTON(ui->parent_enabled_check), policy.enabled);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(ui->parent_limit_spin),
                              policy.daily_limit_minutes >= 0 ? policy.daily_limit_minutes : 45);

    {
        char msg[256];
        if (status.limit_seconds >= 0) {
            (void)kn_snprintf(msg, sizeof(msg),
                              "Used today: %d min  •  Limit: %d min  •  Remaining: %d min  •  %s",
                              status.used_seconds / 60,
                              status.limit_seconds / 60,
                              status.remaining_seconds / 60,
                              status.allowed ? "Within limit" : "Limit reached");
        } else {
            (void)kn_snprintf(msg, sizeof(msg), "Used today: %d min  •  No daily limit set.", status.used_seconds / 60);
        }
        gtk_label_set_text(GTK_LABEL(ui->parent_status_label), msg);
    }

    if (kn_parent_list_activity(&ui->app->db, ui->app->active_profile_id, 20, &activity, &err)) {
        for (i = 0U; i < activity.count; i++) {
            char line[320];
            GtkWidget *row = gtk_list_box_row_new();
            GtkWidget *label;
            (void)kn_snprintf(line, sizeof(line), "%s  •  %s  •  %ds",
                              activity.items[i].occurred_at,
                              activity.items[i].event_type,
                              activity.items[i].duration_seconds);
            label = gtk_label_new(line);
            gtk_widget_set_halign(label, GTK_ALIGN_START);
            gtk_label_set_wrap(GTK_LABEL(label), TRUE);
            gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), label);
            gtk_list_box_append(GTK_LIST_BOX(ui->parent_activity_list), row);
        }
        if (activity.count == 0U) {
            gtk_label_set_text(GTK_LABEL(ui->parents_status), "No activity recorded for this learner yet.");
        } else {
            gtk_label_set_text(GTK_LABEL(ui->parents_status), "Recent local activity is shown below.");
        }
    } else {
        gtk_label_set_text(GTK_LABEL(ui->parents_status), err.message);
    }
}

static void kn_ui_on_parent_save(G_GNUC_UNUSED GtkButton *button, gpointer user_data) {
    KnUi *ui = (KnUi *)user_data;
    KnScreenTimePolicy policy;
    KnError err;
    gboolean enabled;
    int minutes;
    if (!kn_ui_has_active_profile(ui)) {
        gtk_label_set_text(GTK_LABEL(ui->parents_status), "Select a learner profile first.");
        return;
    }
    enabled = gtk_check_button_get_active(GTK_CHECK_BUTTON(ui->parent_enabled_check));
    minutes = (int)gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(ui->parent_limit_spin));
    if (!kn_parent_set_policy(&ui->app->db, ui->app->active_profile_id, enabled ? true : false,
                              enabled ? minutes : -1, &policy, &err)) {
        gtk_label_set_text(GTK_LABEL(ui->parents_status), err.message);
        return;
    }
    kn_ui_refresh_parents(ui);
    gtk_label_set_text(GTK_LABEL(ui->parents_status), "Screen-time policy saved.");
}

static void kn_ui_refresh_settings(KnUi *ui) {
    bool learner_large = ui->app->settings.large_text;
    KnError err;
    gtk_check_button_set_active(GTK_CHECK_BUTTON(ui->settings_audio_check), ui->app->settings.audio_enabled);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(ui->settings_large_text_check), ui->app->settings.large_text);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(ui->settings_reduce_motion_check), ui->app->settings.reduce_motion);
    gtk_editable_set_text(GTK_EDITABLE(ui->settings_music_entry), ui->app->settings.music_file);
    if (kn_ui_has_active_profile(ui)) {
        (void)kn_settings_profile_get_bool(&ui->app->db, ui->app->active_profile_id, "large_text",
                                           ui->app->settings.large_text, &learner_large, &err);
        gtk_widget_set_sensitive(ui->settings_learner_large_text_check, TRUE);
    } else {
        gtk_widget_set_sensitive(ui->settings_learner_large_text_check, FALSE);
    }
    gtk_check_button_set_active(GTK_CHECK_BUTTON(ui->settings_learner_large_text_check), learner_large);
    gtk_label_set_text(GTK_LABEL(ui->settings_status), "Settings are stored locally on this device.");
}

static void kn_ui_apply_large_text(KnUi *ui) {
    bool large = ui->app->settings.large_text;
    KnError err;
    if (kn_ui_has_active_profile(ui)) {
        (void)kn_settings_profile_get_bool(&ui->app->db, ui->app->active_profile_id, "large_text", large, &large, &err);
    }
    if (large) {
        gtk_widget_add_css_class(GTK_WIDGET(ui->window), "large-text");
    } else {
        gtk_widget_remove_css_class(GTK_WIDGET(ui->window), "large-text");
    }
    gtk_stack_set_transition_type(GTK_STACK(ui->content_stack),
                                  ui->app->settings.reduce_motion ? GTK_STACK_TRANSITION_TYPE_NONE : GTK_STACK_TRANSITION_TYPE_CROSSFADE);
}

static void kn_ui_on_music_play(G_GNUC_UNUSED GtkButton *button, gpointer user_data) {
    KnUi *ui = (KnUi *)user_data;
    const char *path = gtk_editable_get_text(GTK_EDITABLE(ui->settings_music_entry));
    bool enabled = gtk_check_button_get_active(GTK_CHECK_BUTTON(ui->settings_audio_check));
    KnError err;
    if (!kn_audio_play(path, enabled, &err)) {
        gtk_label_set_text(GTK_LABEL(ui->settings_status), err.message);
        return;
    }
    gtk_label_set_text(GTK_LABEL(ui->settings_status), "Playing local music...");
}

static void kn_ui_on_music_stop(G_GNUC_UNUSED GtkButton *button, gpointer user_data) {
    KnUi *ui = (KnUi *)user_data;
    kn_audio_stop();
    gtk_label_set_text(GTK_LABEL(ui->settings_status), "Music stopped.");
}

static void kn_ui_on_settings_save(G_GNUC_UNUSED GtkButton *button, gpointer user_data) {
    KnUi *ui = (KnUi *)user_data;
    const char *music = gtk_editable_get_text(GTK_EDITABLE(ui->settings_music_entry));
    KnError err;
    ui->app->settings.audio_enabled = gtk_check_button_get_active(GTK_CHECK_BUTTON(ui->settings_audio_check));
    ui->app->settings.large_text = gtk_check_button_get_active(GTK_CHECK_BUTTON(ui->settings_large_text_check));
    ui->app->settings.reduce_motion = gtk_check_button_get_active(GTK_CHECK_BUTTON(ui->settings_reduce_motion_check));
    (void)kn_snprintf(ui->app->settings.music_file, sizeof(ui->app->settings.music_file), "%s", music != NULL ? music : "");
    kn_ui_save_settings(ui);
    if (kn_ui_has_active_profile(ui)) {
        bool learner_large = gtk_check_button_get_active(GTK_CHECK_BUTTON(ui->settings_learner_large_text_check));
        if (!kn_settings_profile_set_bool(&ui->app->db, ui->app->active_profile_id, "large_text", learner_large, &err)) {
            gtk_label_set_text(GTK_LABEL(ui->settings_status), err.message);
            return;
        }
    }
    kn_ui_apply_large_text(ui);
    gtk_label_set_text(GTK_LABEL(ui->settings_status), "Settings saved.");
}

static void kn_ui_on_import_content(G_GNUC_UNUSED GtkButton *button, gpointer user_data) {
    KnUi *ui = (KnUi *)user_data;
    const char *url = gtk_editable_get_text(GTK_EDITABLE(ui->settings_import_entry));
    char body[1024 * 256];
    KnHttpResult result;
    KnError err;
    char path[KN_MAX_PATH];
    FILE *fp;

    if (url == NULL || url[0] == '\0') {
        gtk_label_set_text(GTK_LABEL(ui->settings_import_status), "Enter an http:// URL to a lesson JSON file.");
        return;
    }
    if (strncmp(url, "https://", 8) == 0) {
        gtk_label_set_text(GTK_LABEL(ui->settings_import_status),
                           "HTTPS is not supported by the built-in C client. Use http:// or copy the JSON file into content_samples/.");
        return;
    }
    if (!kn_net_http_get(url, body, sizeof(body), &result, &err)) {
        gtk_label_set_text(GTK_LABEL(ui->settings_import_status), err.message);
        return;
    }
    /* Save as imported-<timestamp>.json in content dir. */
    {
        char name[128];
        (void)kn_snprintf(name, sizeof(name), "imported-%ld.json", (long)kn_utc_now_epoch());
        if (!kn_path_join(path, sizeof(path), ui->app->paths.content_dir, name)) {
            gtk_label_set_text(GTK_LABEL(ui->settings_import_status), "Content path is too long.");
            return;
        }
    }
    fp = fopen(path, "wb");
    if (fp == NULL) {
        gtk_label_set_text(GTK_LABEL(ui->settings_import_status), "Unable to save imported content.");
        return;
    }
    fputs(body, fp);
    fclose(fp);

    /* Reload content */
    if (!kn_content_load_dir(ui->app->paths.content_dir, &ui->app->content, &err)) {
        gtk_label_set_text(GTK_LABEL(ui->settings_import_status), err.message);
        return;
    }
    kn_ui_rebuild_subject_filter(ui);
    kn_ui_refresh_lessons(ui);
    gtk_label_set_text(GTK_LABEL(ui->settings_import_status), "Content imported and loaded. Check the Lessons page.");
}

static void kn_ui_on_onboard_create(G_GNUC_UNUSED GtkButton *button, gpointer user_data) {
    KnUi *ui = (KnUi *)user_data;
    const char *name = gtk_editable_get_text(GTK_EDITABLE(ui->onboard_name_entry));
    int grade_index = (int)gtk_drop_down_get_selected(GTK_DROP_DOWN(ui->onboard_grade_combo));
    KnProfile created;
    KnError err;
    if (!kn_profile_create(&ui->app->db, name, kn_grade_at_index(grade_index), "{}", &created, &err)) {
        gtk_label_set_text(GTK_LABEL(ui->onboard_status), err.message);
        return;
    }
    (void)kn_snprintf(ui->app->active_profile_id, sizeof(ui->app->active_profile_id), "%s", created.id);
    (void)kn_snprintf(ui->app->settings.active_profile_id, sizeof(ui->app->settings.active_profile_id), "%s", created.id);
    kn_ui_save_settings(ui);
    gtk_stack_set_visible_child_name(GTK_STACK(ui->root_stack), "main");
    kn_ui_refresh_all(ui);
    kn_ui_show_page(ui, KN_PAGE_HOME);
    kn_ui_set_status(ui, "Welcome to KidNet!");
}

static void kn_ui_maybe_show_onboarding(KnUi *ui) {
    KnProfileList list;
    KnError err;
    if (!kn_profile_list(&ui->app->db, &list, &err)) {
        gtk_stack_set_visible_child_name(GTK_STACK(ui->root_stack), "main");
        kn_ui_set_status(ui, err.message);
        return;
    }
    if (list.count == 0U) {
        gtk_stack_set_visible_child_name(GTK_STACK(ui->root_stack), "onboarding");
        return;
    }
    /* restore active profile */
    if (ui->app->settings.active_profile_id[0] != '\0') {
        KnProfile p;
        if (kn_profile_get(&ui->app->db, ui->app->settings.active_profile_id, &p, &err)) {
            (void)kn_snprintf(ui->app->active_profile_id, sizeof(ui->app->active_profile_id), "%s", p.id);
        }
    }
    if (ui->app->active_profile_id[0] == '\0' && list.count > 0U) {
        (void)kn_snprintf(ui->app->active_profile_id, sizeof(ui->app->active_profile_id), "%s", list.items[0].id);
        (void)kn_snprintf(ui->app->settings.active_profile_id, sizeof(ui->app->settings.active_profile_id), "%s", list.items[0].id);
        kn_ui_save_settings(ui);
    }
    gtk_stack_set_visible_child_name(GTK_STACK(ui->root_stack), "main");
}

static GtkWidget *kn_ui_make_nav_button(KnUi *ui, const char *label, const char *page_name) {
    GtkWidget *btn = gtk_button_new_with_label(label);
    gtk_widget_add_css_class(btn, "nav-btn");
    gtk_widget_set_halign(btn, GTK_ALIGN_FILL);
    g_object_set_data_full(G_OBJECT(btn), "kn-page", g_strdup(page_name), g_free);
    g_signal_connect(btn, "clicked", G_CALLBACK(kn_ui_on_nav), ui);
    return btn;
}

static GtkWidget *kn_ui_page_wrap(const char *title, const char *subtitle, GtkWidget **out_body) {
    GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    GtkWidget *title_label = gtk_label_new(title);
    GtkWidget *subtitle_label = gtk_label_new(subtitle);
    GtkWidget *body = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);

    gtk_widget_set_margin_top(page, 18);
    gtk_widget_set_margin_bottom(page, 18);
    gtk_widget_set_margin_start(page, 18);
    gtk_widget_set_margin_end(page, 18);

    gtk_widget_add_css_class(title_label, "page-title");
    gtk_widget_set_halign(title_label, GTK_ALIGN_START);
    gtk_label_set_wrap(GTK_LABEL(title_label), TRUE);

    gtk_widget_add_css_class(subtitle_label, "muted");
    gtk_widget_set_halign(subtitle_label, GTK_ALIGN_START);
    gtk_label_set_wrap(GTK_LABEL(subtitle_label), TRUE);

    gtk_box_append(GTK_BOX(page), title_label);
    gtk_box_append(GTK_BOX(page), subtitle_label);
    gtk_box_append(GTK_BOX(page), body);
    *out_body = body;
    return page;
}

static GtkWidget *kn_ui_scrolled(GtkWidget *child) {
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), child);
    gtk_widget_set_vexpand(sw, TRUE);
    return sw;
}

static void kn_ui_load_css(void) {
    GtkCssProvider *provider = gtk_css_provider_new();
    const char *css =
        "window { background: #b8f5fb; }\n"
        ".root-main { background: #b8f5fb; }\n"
        ".sidebar { background: #5a3198; padding: 16px; }\n"
        ".brand { font-size: 30px; font-weight: 800; color: #fff3a5; margin-bottom: 2px; }\n"
        ".tagline { color: #d7faff; font-weight: 700; margin-bottom: 12px; }\n"
        ".nav-btn { background: rgba(255,255,255,0.12); color: #fff8dc; border-radius: 12px; padding: 10px; font-weight: 700; }\n"
        ".nav-btn:hover { background: #ff8a24; color: #351961; }\n"
        ".page-title { font-size: 28px; font-weight: 800; color: #53308e; }\n"
        ".section-title { font-size: 20px; font-weight: 700; color: #482b80; }\n"
        ".muted { color: #4e4568; }\n"
        ".card { background: #fffde5; border-radius: 16px; padding: 14px; border: 2px solid #65459a; }\n"
        ".home-card { background: #fff7b8; border-radius: 18px; padding: 16px; border: 2px solid #7a55ad; min-width: 140px; }\n"
        ".hero { background: #64d5ed; border-radius: 20px; padding: 20px; border: 3px solid #fff2a1; }\n"
        ".lesson-title { font-weight: 700; color: #2f2454; }\n"
        ".question-card { background: #fffde5; border-radius: 12px; }\n"
        ".question-prompt { font-weight: 700; color: #3e2a70; }\n"
        ".danger { color: #a12626; }\n"
        ".status { color: #3d3560; padding: 4px 0; }\n"
        ".large-text label, .large-text button, .large-text entry, .large-text spinbutton { font-size: 18px; }\n"
        ".large-text .page-title { font-size: 34px; }\n";
    gtk_css_provider_load_from_string(provider, css);
    gtk_style_context_add_provider_for_display(gdk_display_get_default(),
                                               GTK_STYLE_PROVIDER(provider),
                                               GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(provider);
}

static void kn_ui_build_home(KnUi *ui) {
    GtkWidget *body;
    GtkWidget *page = kn_ui_page_wrap("KidNet", "A little learning world, right on this device.", &body);
    GtkWidget *hero = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    GtkWidget *hero_title = gtk_label_new("Your learning world");
    GtkWidget *hero_sub = gtk_label_new("Big discoveries start with one little step. Everything stays on this device.");
    GtkWidget *cards = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    GtkWidget *card1 = gtk_button_new_with_label("Lessons\nFind something new to learn");
    GtkWidget *card2 = gtk_button_new_with_label("Learners\nChoose or add a profile");
    GtkWidget *card3 = gtk_button_new_with_label("Grown-ups\nScreen-time and activity");
    GtkWidget *summary_card = gtk_frame_new(NULL);
    GtkWidget *summary_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    GtkWidget *summary_title = gtk_label_new("Progress");

    gtk_widget_add_css_class(hero, "hero");
    gtk_widget_add_css_class(hero_title, "section-title");
    gtk_widget_set_halign(hero_title, GTK_ALIGN_START);
    gtk_widget_set_halign(hero_sub, GTK_ALIGN_START);
    gtk_label_set_wrap(GTK_LABEL(hero_sub), TRUE);
    gtk_box_append(GTK_BOX(hero), hero_title);
    gtk_box_append(GTK_BOX(hero), hero_sub);

    ui->home_greeting = gtk_label_new("Hi!");
    gtk_widget_add_css_class(ui->home_greeting, "page-title");
    gtk_widget_set_halign(ui->home_greeting, GTK_ALIGN_START);

    gtk_widget_add_css_class(card1, "home-card");
    gtk_widget_add_css_class(card2, "home-card");
    gtk_widget_add_css_class(card3, "home-card");
    gtk_widget_set_hexpand(card1, TRUE);
    gtk_widget_set_hexpand(card2, TRUE);
    gtk_widget_set_hexpand(card3, TRUE);
    g_signal_connect(card1, "clicked", G_CALLBACK(kn_ui_on_home_lessons), ui);
    g_signal_connect(card2, "clicked", G_CALLBACK(kn_ui_on_home_profiles), ui);
    g_signal_connect(card3, "clicked", G_CALLBACK(kn_ui_on_home_parents), ui);
    gtk_box_append(GTK_BOX(cards), card1);
    gtk_box_append(GTK_BOX(cards), card2);
    gtk_box_append(GTK_BOX(cards), card3);

    gtk_widget_add_css_class(summary_title, "section-title");
    gtk_widget_set_halign(summary_title, GTK_ALIGN_START);
    ui->home_summary = gtk_label_new("Lessons completed: 0");
    gtk_widget_set_halign(ui->home_summary, GTK_ALIGN_START);
    gtk_label_set_wrap(GTK_LABEL(ui->home_summary), TRUE);
    ui->home_resume_button = gtk_button_new_with_label("Go to lessons");
    g_signal_connect(ui->home_resume_button, "clicked", G_CALLBACK(kn_ui_on_home_lessons), ui);
    gtk_box_append(GTK_BOX(summary_box), summary_title);
    gtk_box_append(GTK_BOX(summary_box), ui->home_summary);
    gtk_box_append(GTK_BOX(summary_box), ui->home_resume_button);
    gtk_widget_set_margin_top(summary_box, 10);
    gtk_widget_set_margin_bottom(summary_box, 10);
    gtk_widget_set_margin_start(summary_box, 10);
    gtk_widget_set_margin_end(summary_box, 10);
    gtk_frame_set_child(GTK_FRAME(summary_card), summary_box);

    gtk_box_append(GTK_BOX(body), ui->home_greeting);
    gtk_box_append(GTK_BOX(body), hero);
    gtk_box_append(GTK_BOX(body), cards);
    gtk_box_append(GTK_BOX(body), summary_card);

    gtk_stack_add_named(GTK_STACK(ui->content_stack), kn_ui_scrolled(page), "home");
}

static void kn_ui_build_lessons(KnUi *ui) {
    GtkWidget *body;
    GtkWidget *page = kn_ui_page_wrap("Lessons", "Pick a lesson. Your answers and progress are saved locally.", &body);
    GtkWidget *filters = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *grade_label = gtk_label_new("Grade:");
    GtkWidget *subject_label = gtk_label_new("Subject:");
    GtkWidget *open_btn = gtk_button_new_with_label("Open selected lesson");
    GtkWidget *list_frame = gtk_frame_new(NULL);

    ui->lessons_grade_combo = gtk_drop_down_new(NULL, NULL);
    {
        GtkStringList *grades = gtk_string_list_new(NULL);
        int i;
        gtk_string_list_append(grades, "All grade bands");
        for (i = 0; i < KN_GRADE_COUNT; i++) {
            gtk_string_list_append(grades, kn_grade_at_index(i));
        }
        gtk_drop_down_set_model(GTK_DROP_DOWN(ui->lessons_grade_combo), G_LIST_MODEL(grades));
        g_object_unref(grades);
        gtk_drop_down_set_selected(GTK_DROP_DOWN(ui->lessons_grade_combo), 0);
    }

    ui->lessons_subject_combo = gtk_drop_down_new(NULL, NULL);
    kn_ui_rebuild_subject_filter(ui);

    ui->lessons_list = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(ui->lessons_list), GTK_SELECTION_SINGLE);
    g_signal_connect(ui->lessons_list, "row-activated", G_CALLBACK(kn_ui_on_lesson_row_activated), ui);
    gtk_frame_set_child(GTK_FRAME(list_frame), kn_ui_scrolled(ui->lessons_list));
    gtk_widget_set_vexpand(list_frame, TRUE);

    ui->lessons_status = gtk_label_new("");
    gtk_widget_add_css_class(ui->lessons_status, "muted");
    gtk_widget_set_halign(ui->lessons_status, GTK_ALIGN_START);

    g_signal_connect_swapped(ui->lessons_grade_combo, "notify::selected", G_CALLBACK(kn_ui_refresh_lessons), ui);
    g_signal_connect_swapped(ui->lessons_subject_combo, "notify::selected", G_CALLBACK(kn_ui_refresh_lessons), ui);
    g_signal_connect(open_btn, "clicked", G_CALLBACK(kn_ui_on_open_lesson), ui);

    gtk_box_append(GTK_BOX(filters), grade_label);
    gtk_box_append(GTK_BOX(filters), ui->lessons_grade_combo);
    gtk_box_append(GTK_BOX(filters), subject_label);
    gtk_box_append(GTK_BOX(filters), ui->lessons_subject_combo);
    gtk_box_append(GTK_BOX(filters), open_btn);

    gtk_box_append(GTK_BOX(body), filters);
    gtk_box_append(GTK_BOX(body), list_frame);
    gtk_box_append(GTK_BOX(body), ui->lessons_status);

    gtk_stack_add_named(GTK_STACK(ui->content_stack), page, "lessons");
}

static void kn_ui_build_quiz(KnUi *ui) {
    GtkWidget *body;
    GtkWidget *page = kn_ui_page_wrap("Lesson", "", &body);
    GtkWidget *actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *submit = gtk_button_new_with_label("Check Answers");
    GtkWidget *back = gtk_button_new_with_label("Back to lessons");
    GtkWidget *questions_scroll;

    ui->quiz_title = gtk_label_new("Lesson");
    gtk_widget_add_css_class(ui->quiz_title, "page-title");
    gtk_widget_set_halign(ui->quiz_title, GTK_ALIGN_START);
    gtk_label_set_wrap(GTK_LABEL(ui->quiz_title), TRUE);

    ui->quiz_subtitle = gtk_label_new("");
    gtk_widget_add_css_class(ui->quiz_subtitle, "muted");
    gtk_widget_set_halign(ui->quiz_subtitle, GTK_ALIGN_START);
    gtk_label_set_wrap(GTK_LABEL(ui->quiz_subtitle), TRUE);

    ui->quiz_questions_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    questions_scroll = kn_ui_scrolled(ui->quiz_questions_box);

    ui->quiz_result = gtk_label_new("");
    gtk_widget_set_halign(ui->quiz_result, GTK_ALIGN_START);
    gtk_label_set_wrap(GTK_LABEL(ui->quiz_result), TRUE);
    gtk_widget_add_css_class(ui->quiz_result, "section-title");

    g_signal_connect(submit, "clicked", G_CALLBACK(kn_ui_on_quiz_submit), ui);
    g_signal_connect(back, "clicked", G_CALLBACK(kn_ui_on_quiz_back), ui);

    gtk_box_append(GTK_BOX(actions), submit);
    gtk_box_append(GTK_BOX(actions), back);

    /* Replace title labels from wrapper: simpler to just add our own */
    gtk_box_append(GTK_BOX(body), ui->quiz_title);
    gtk_box_append(GTK_BOX(body), ui->quiz_subtitle);
    gtk_box_append(GTK_BOX(body), questions_scroll);
    gtk_box_append(GTK_BOX(body), ui->quiz_result);
    gtk_box_append(GTK_BOX(body), actions);

    gtk_stack_add_named(GTK_STACK(ui->content_stack), kn_ui_scrolled(page), "quiz");
}

static void kn_ui_build_profiles(KnUi *ui) {
    GtkWidget *body;
    GtkWidget *page = kn_ui_page_wrap("Learners", "Profiles keep progress and settings separate on this device.", &body);
    GtkWidget *list_frame = gtk_frame_new(NULL);
    GtkWidget *form = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *name_label = gtk_label_new("Name:");
    GtkWidget *grade_label = gtk_label_new("Grade:");
    GtkWidget *add_btn = gtk_button_new_with_label("Add learner");
    GtkWidget *actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *use_btn = gtk_button_new_with_label("Use selected");
    GtkWidget *save_btn = gtk_button_new_with_label("Update selected");
    GtkWidget *delete_btn = gtk_button_new_with_label("Delete selected");

    ui->profiles_list = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(ui->profiles_list), GTK_SELECTION_SINGLE);
    g_signal_connect(ui->profiles_list, "row-selected", G_CALLBACK(kn_ui_on_profile_row_selected), ui);
    gtk_frame_set_child(GTK_FRAME(list_frame), kn_ui_scrolled(ui->profiles_list));
    gtk_widget_set_vexpand(list_frame, TRUE);

    ui->profile_name_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(ui->profile_name_entry), "Learner name");
    ui->profile_grade_combo = kn_make_grade_dropdown();

    ui->profiles_status = gtk_label_new("");
    gtk_widget_add_css_class(ui->profiles_status, "muted");
    gtk_widget_set_halign(ui->profiles_status, GTK_ALIGN_START);
    gtk_label_set_wrap(GTK_LABEL(ui->profiles_status), TRUE);

    g_signal_connect(add_btn, "clicked", G_CALLBACK(kn_ui_on_profile_add), ui);
    g_signal_connect(use_btn, "clicked", G_CALLBACK(kn_ui_on_profile_use), ui);
    g_signal_connect(save_btn, "clicked", G_CALLBACK(kn_ui_on_profile_save_edit), ui);
    g_signal_connect(delete_btn, "clicked", G_CALLBACK(kn_ui_on_profile_delete), ui);

    gtk_box_append(GTK_BOX(form), name_label);
    gtk_box_append(GTK_BOX(form), ui->profile_name_entry);
    gtk_box_append(GTK_BOX(form), grade_label);
    gtk_box_append(GTK_BOX(form), ui->profile_grade_combo);
    gtk_box_append(GTK_BOX(form), add_btn);

    gtk_box_append(GTK_BOX(actions), use_btn);
    gtk_box_append(GTK_BOX(actions), save_btn);
    gtk_box_append(GTK_BOX(actions), delete_btn);

    gtk_box_append(GTK_BOX(body), list_frame);
    gtk_box_append(GTK_BOX(body), form);
    gtk_box_append(GTK_BOX(body), actions);
    gtk_box_append(GTK_BOX(body), ui->profiles_status);

    gtk_stack_add_named(GTK_STACK(ui->content_stack), page, "profiles");
}

static void kn_ui_build_parents(KnUi *ui) {
    GtkWidget *body;
    GtkWidget *page = kn_ui_page_wrap("Grown-ups", "Set a daily screen-time limit and review recent local activity.", &body);
    GtkWidget *controls = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *limit_label = gtk_label_new("Daily limit (minutes):");
    GtkWidget *save_btn = gtk_button_new_with_label("Save policy");
    GtkWidget *activity_frame = gtk_frame_new("Recent activity");

    ui->parent_enabled_check = gtk_check_button_new_with_label("Enable daily screen-time limit");
    ui->parent_limit_spin = gtk_spin_button_new_with_range(0, 1440, 5);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(ui->parent_limit_spin), 45);

    ui->parent_status_label = gtk_label_new("");
    gtk_widget_add_css_class(ui->parent_status_label, "section-title");
    gtk_widget_set_halign(ui->parent_status_label, GTK_ALIGN_START);
    gtk_label_set_wrap(GTK_LABEL(ui->parent_status_label), TRUE);

    ui->parents_status = gtk_label_new("");
    gtk_widget_add_css_class(ui->parents_status, "muted");
    gtk_widget_set_halign(ui->parents_status, GTK_ALIGN_START);
    gtk_label_set_wrap(GTK_LABEL(ui->parents_status), TRUE);

    ui->parent_activity_list = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(ui->parent_activity_list), GTK_SELECTION_NONE);
    gtk_frame_set_child(GTK_FRAME(activity_frame), kn_ui_scrolled(ui->parent_activity_list));
    gtk_widget_set_vexpand(activity_frame, TRUE);

    g_signal_connect(save_btn, "clicked", G_CALLBACK(kn_ui_on_parent_save), ui);

    gtk_box_append(GTK_BOX(controls), ui->parent_enabled_check);
    gtk_box_append(GTK_BOX(controls), limit_label);
    gtk_box_append(GTK_BOX(controls), ui->parent_limit_spin);
    gtk_box_append(GTK_BOX(controls), save_btn);

    gtk_box_append(GTK_BOX(body), ui->parent_status_label);
    gtk_box_append(GTK_BOX(body), controls);
    gtk_box_append(GTK_BOX(body), activity_frame);
    gtk_box_append(GTK_BOX(body), ui->parents_status);

    gtk_stack_add_named(GTK_STACK(ui->content_stack), page, "parents");
}

static void kn_ui_build_games(KnUi *ui) {
    GtkWidget *body;
    GtkWidget *page = kn_ui_page_wrap("Games", "Games can be added as local modules. No fake games are shown.", &body);
    KnGameList games;
    GtkWidget *frame = gtk_frame_new(NULL);
    GtkWidget *list = gtk_list_box_new();
    size_t i;

    kn_games_list(&games);
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_NONE);
    if (games.count == 0U) {
        GtkWidget *row = gtk_list_box_row_new();
        GtkWidget *label = gtk_label_new("No games are installed yet. The Games area is ready for real local game modules.");
        gtk_widget_set_halign(label, GTK_ALIGN_START);
        gtk_label_set_wrap(GTK_LABEL(label), TRUE);
        gtk_widget_set_margin_top(label, 10);
        gtk_widget_set_margin_bottom(label, 10);
        gtk_widget_set_margin_start(label, 10);
        gtk_widget_set_margin_end(label, 10);
        gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), label);
        gtk_list_box_append(GTK_LIST_BOX(list), row);
    } else {
        for (i = 0U; i < games.count; i++) {
            GtkWidget *row = gtk_list_box_row_new();
            GtkWidget *label = gtk_label_new(games.items[i]->name);
            gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), label);
            gtk_list_box_append(GTK_LIST_BOX(list), row);
        }
    }
    gtk_frame_set_child(GTK_FRAME(frame), list);
    gtk_box_append(GTK_BOX(body), frame);
    gtk_stack_add_named(GTK_STACK(ui->content_stack), page, "games");
}

static void kn_ui_build_settings(KnUi *ui) {
    GtkWidget *body;
    GtkWidget *page = kn_ui_page_wrap("Settings", "Local preferences for this device and learner.", &body);
    GtkWidget *card = gtk_frame_new(NULL);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    GtkWidget *save_btn = gtk_button_new_with_label("Save settings");
    GtkWidget *import_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *import_label = gtk_label_new("Import lesson JSON (http:// URL):");
    GtkWidget *import_btn = gtk_button_new_with_label("Import");
    GtkWidget *about = gtk_label_new("KidNet C17/GTK4. Lessons, profiles, progress, and controls are stored locally. No account required.");

    ui->settings_audio_check = gtk_check_button_new_with_label("Enable local audio");
    ui->settings_large_text_check = gtk_check_button_new_with_label("Use larger text for the app");
    ui->settings_reduce_motion_check = gtk_check_button_new_with_label("Reduce motion");
    ui->settings_learner_large_text_check = gtk_check_button_new_with_label("Use larger text for this learner");

    ui->settings_music_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(ui->settings_music_entry), "Optional local music file path (not bundled)");

    ui->settings_import_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(ui->settings_import_entry), "http://localhost:8000/lesson.json");
    gtk_widget_set_hexpand(ui->settings_import_entry, TRUE);

    ui->settings_status = gtk_label_new("");
    gtk_widget_add_css_class(ui->settings_status, "muted");
    gtk_widget_set_halign(ui->settings_status, GTK_ALIGN_START);
    gtk_label_set_wrap(GTK_LABEL(ui->settings_status), TRUE);

    ui->settings_import_status = gtk_label_new("");
    gtk_widget_add_css_class(ui->settings_import_status, "muted");
    gtk_widget_set_halign(ui->settings_import_status, GTK_ALIGN_START);
    gtk_label_set_wrap(GTK_LABEL(ui->settings_import_status), TRUE);

    g_signal_connect(save_btn, "clicked", G_CALLBACK(kn_ui_on_settings_save), ui);
    g_signal_connect(import_btn, "clicked", G_CALLBACK(kn_ui_on_import_content), ui);

    gtk_box_append(GTK_BOX(import_row), import_label);
    gtk_box_append(GTK_BOX(import_row), ui->settings_import_entry);
    gtk_box_append(GTK_BOX(import_row), import_btn);

    gtk_widget_set_margin_top(box, 12);
    gtk_widget_set_margin_bottom(box, 12);
    gtk_widget_set_margin_start(box, 12);
    gtk_widget_set_margin_end(box, 12);

    gtk_box_append(GTK_BOX(box), ui->settings_audio_check);
    gtk_box_append(GTK_BOX(box), ui->settings_large_text_check);
    gtk_box_append(GTK_BOX(box), ui->settings_reduce_motion_check);
    gtk_box_append(GTK_BOX(box), ui->settings_learner_large_text_check);
    {
        GtkWidget *music_buttons = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        GtkWidget *play_music_btn = gtk_button_new_with_label("Play music");
        GtkWidget *stop_music_btn = gtk_button_new_with_label("Stop music");
        GtkWidget *choose_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        g_signal_connect(play_music_btn, "clicked", G_CALLBACK(kn_ui_on_music_play), ui);
        g_signal_connect(stop_music_btn, "clicked", G_CALLBACK(kn_ui_on_music_stop), ui);
        gtk_widget_set_hexpand(ui->settings_music_entry, TRUE);
        gtk_box_append(GTK_BOX(music_buttons), play_music_btn);
        gtk_box_append(GTK_BOX(music_buttons), stop_music_btn);
        gtk_box_append(GTK_BOX(choose_row), ui->settings_music_entry);
        gtk_box_append(GTK_BOX(box), gtk_label_new("Optional local music file path (not bundled):"));
        gtk_box_append(GTK_BOX(box), choose_row);
        gtk_box_append(GTK_BOX(box), music_buttons);
    }
    gtk_box_append(GTK_BOX(box), save_btn);
    gtk_box_append(GTK_BOX(box), ui->settings_status);
    gtk_box_append(GTK_BOX(box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
    gtk_box_append(GTK_BOX(box), import_row);
    gtk_box_append(GTK_BOX(box), ui->settings_import_status);
    gtk_box_append(GTK_BOX(box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
    gtk_widget_set_halign(about, GTK_ALIGN_START);
    gtk_label_set_wrap(GTK_LABEL(about), TRUE);
    gtk_box_append(GTK_BOX(box), about);

    gtk_frame_set_child(GTK_FRAME(card), box);
    gtk_box_append(GTK_BOX(body), card);
    gtk_stack_add_named(GTK_STACK(ui->content_stack), kn_ui_scrolled(page), "settings");
}

static void kn_ui_build_onboarding(KnUi *ui) {
    GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    GtkWidget *title = gtk_label_new("Welcome to KidNet!");
    GtkWidget *subtitle = gtk_label_new("Let's make a learner profile to get started. Everything stays on this device.");
    GtkWidget *card = gtk_frame_new(NULL);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    GtkWidget *name_label = gtk_label_new("Learner name");
    GtkWidget *grade_label = gtk_label_new("Grade band");
    GtkWidget *create = gtk_button_new_with_label("Create learner profile");

    gtk_widget_set_halign(page, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(page, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_top(page, 30);
    gtk_widget_set_margin_bottom(page, 30);
    gtk_widget_set_margin_start(page, 30);
    gtk_widget_set_margin_end(page, 30);

    gtk_widget_add_css_class(title, "page-title");
    gtk_widget_add_css_class(subtitle, "muted");
    gtk_label_set_wrap(GTK_LABEL(subtitle), TRUE);
    gtk_widget_set_halign(title, GTK_ALIGN_CENTER);
    gtk_widget_set_halign(subtitle, GTK_ALIGN_CENTER);

    ui->onboard_name_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(ui->onboard_name_entry), "Name");
    ui->onboard_grade_combo = kn_make_grade_dropdown();
    ui->onboard_status = gtk_label_new("");
    gtk_widget_add_css_class(ui->onboard_status, "muted");
    gtk_label_set_wrap(GTK_LABEL(ui->onboard_status), TRUE);

    g_signal_connect(create, "clicked", G_CALLBACK(kn_ui_on_onboard_create), ui);

    gtk_widget_set_margin_top(box, 16);
    gtk_widget_set_margin_bottom(box, 16);
    gtk_widget_set_margin_start(box, 16);
    gtk_widget_set_margin_end(box, 16);

    gtk_box_append(GTK_BOX(box), name_label);
    gtk_box_append(GTK_BOX(box), ui->onboard_name_entry);
    gtk_box_append(GTK_BOX(box), grade_label);
    gtk_box_append(GTK_BOX(box), ui->onboard_grade_combo);
    gtk_box_append(GTK_BOX(box), create);
    gtk_box_append(GTK_BOX(box), ui->onboard_status);
    gtk_frame_set_child(GTK_FRAME(card), box);

    gtk_box_append(GTK_BOX(page), title);
    gtk_box_append(GTK_BOX(page), subtitle);
    gtk_box_append(GTK_BOX(page), card);

    gtk_stack_add_named(GTK_STACK(ui->root_stack), page, "onboarding");
}

static void kn_ui_activate(GtkApplication *gtk_app, gpointer user_data) {
    KnUi *ui = (KnUi *)user_data;
    GtkWidget *window;
    GtkWidget *main;
    GtkWidget *sidebar;
    GtkWidget *content_area;
    GtkWidget *header;
    GtkWidget *brand;
    GtkWidget *tagline;
    GtkWidget *nav_home;
    GtkWidget *nav_lessons;
    GtkWidget *nav_profiles;
    GtkWidget *nav_parents;
    GtkWidget *nav_games;
    GtkWidget *nav_settings;
    GtkWidget *spacer;

    ui->gtk_app = gtk_app;
    kn_ui_load_css();

    window = gtk_application_window_new(gtk_app);
    ui->window = GTK_WINDOW(window);
    gtk_window_set_title(GTK_WINDOW(window), "KidNet");
    gtk_window_set_default_size(GTK_WINDOW(window), 1180, 760);

    ui->root_stack = gtk_stack_new();
    gtk_window_set_child(GTK_WINDOW(window), ui->root_stack);

    main = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(main, "root-main");
    sidebar = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_add_css_class(sidebar, "sidebar");
    gtk_widget_set_size_request(sidebar, 240, -1);

    brand = gtk_label_new("KidNet");
    gtk_widget_add_css_class(brand, "brand");
    gtk_widget_set_halign(brand, GTK_ALIGN_START);
    tagline = gtk_label_new("LEARN • PLAY • GROW");
    gtk_widget_add_css_class(tagline, "tagline");
    gtk_widget_set_halign(tagline, GTK_ALIGN_START);

    nav_home = kn_ui_make_nav_button(ui, "Home", "home");
    nav_lessons = kn_ui_make_nav_button(ui, "Lessons", "lessons");
    nav_profiles = kn_ui_make_nav_button(ui, "Learners", "profiles");
    nav_parents = kn_ui_make_nav_button(ui, "Grown-ups", "parents");
    nav_games = kn_ui_make_nav_button(ui, "Games", "games");
    nav_settings = kn_ui_make_nav_button(ui, "Settings", "settings");

    spacer = gtk_label_new("");
    gtk_widget_set_vexpand(spacer, TRUE);

    ui->status_label = gtk_label_new("Offline learning • This device");
    gtk_widget_add_css_class(ui->status_label, "muted");
    gtk_widget_set_halign(ui->status_label, GTK_ALIGN_START);
    gtk_label_set_wrap(GTK_LABEL(ui->status_label), TRUE);

    gtk_box_append(GTK_BOX(sidebar), brand);
    gtk_box_append(GTK_BOX(sidebar), tagline);
    gtk_box_append(GTK_BOX(sidebar), nav_home);
    gtk_box_append(GTK_BOX(sidebar), nav_lessons);
    gtk_box_append(GTK_BOX(sidebar), nav_profiles);
    gtk_box_append(GTK_BOX(sidebar), nav_parents);
    gtk_box_append(GTK_BOX(sidebar), nav_games);
    gtk_box_append(GTK_BOX(sidebar), nav_settings);
    gtk_box_append(GTK_BOX(sidebar), spacer);
    gtk_box_append(GTK_BOX(sidebar), ui->status_label);

    content_area = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_set_hexpand(content_area, TRUE);
    gtk_widget_set_vexpand(content_area, TRUE);

    header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_margin_top(header, 12);
    gtk_widget_set_margin_start(header, 18);
    gtk_widget_set_margin_end(header, 18);
    ui->profile_label = gtk_label_new("Learner: not selected");
    gtk_widget_add_css_class(ui->profile_label, "section-title");
    gtk_widget_set_halign(ui->profile_label, GTK_ALIGN_START);
    gtk_widget_set_hexpand(ui->profile_label, TRUE);
    gtk_label_set_xalign(GTK_LABEL(ui->profile_label), 0.0f);

    {
        GtkWidget *top_status = gtk_label_new("Offline-first");
        gtk_widget_add_css_class(top_status, "muted");
        gtk_box_append(GTK_BOX(header), ui->profile_label);
        gtk_box_append(GTK_BOX(header), top_status);
    }

    ui->content_stack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(ui->content_stack), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    gtk_widget_set_vexpand(ui->content_stack, TRUE);

    gtk_box_append(GTK_BOX(content_area), header);
    gtk_box_append(GTK_BOX(content_area), ui->content_stack);

    gtk_box_append(GTK_BOX(main), sidebar);
    gtk_box_append(GTK_BOX(main), content_area);
    gtk_stack_add_named(GTK_STACK(ui->root_stack), main, "main");

    kn_ui_build_onboarding(ui);
    kn_ui_build_home(ui);
    kn_ui_build_lessons(ui);
    kn_ui_build_quiz(ui);
    kn_ui_build_profiles(ui);
    kn_ui_build_parents(ui);
    kn_ui_build_games(ui);
    kn_ui_build_settings(ui);

    kn_ui_maybe_show_onboarding(ui);
    kn_ui_refresh_all(ui);
    kn_ui_apply_large_text(ui);

    if (gtk_stack_get_visible_child_name(GTK_STACK(ui->root_stack)) != NULL &&
        strcmp(gtk_stack_get_visible_child_name(GTK_STACK(ui->root_stack)), "main") == 0) {
        if (kn_ui_has_active_profile(ui)) {
            kn_ui_show_page(ui, KN_PAGE_HOME);
        } else {
            kn_ui_show_page(ui, KN_PAGE_PROFILES);
        }
    }

    gtk_window_present(GTK_WINDOW(window));
}

int kn_ui_run(int argc, char **argv, KnApp *app) {
    KnUi ui;
    GtkApplication *gtk_app;
    int status;

    memset(&ui, 0, sizeof(ui));
    ui.app = app;
    ui.current_page = KN_PAGE_HOME;

    gtk_app = gtk_application_new("org.kidnet.KidNet", G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(gtk_app, "activate", G_CALLBACK(kn_ui_activate), &ui);
    status = g_application_run(G_APPLICATION(gtk_app), argc, argv);

    kn_audio_stop();
    kn_ui_free_quiz_groups(&ui);
    g_object_unref(gtk_app);
    return status;
}
