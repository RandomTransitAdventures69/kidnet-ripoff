#include "ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio.h"
#include "games.h"
#include "net.h"
#include "parent.h"
#include "profile.h"
#include "progress.h"

#define KN_NAV_COUNT 6
#define KN_LESSON_MARK_BUF 512

typedef struct {
    const char *route;
    const char *label;
} KnNavItem;

static const KnNavItem KN_NAV_ITEMS[KN_NAV_COUNT] = {
    { "home", "⌂   Home" },
    { "lessons", "✦   Lessons" },
    { "profiles", "☺   Profiles" },
    { "parents", "♡   Grown-ups" },
    { "games", "▣   Games" },
    { "settings", "⚙   Settings" }
};

typedef struct {
    KnApp *app;
    GtkApplication *gtk_app;
    GtkWidget *window;
    GtkWidget *root_box;
    GtkWidget *sidebar;
    GtkWidget *page_box;
    GtkWidget *footer;
    GtkWidget *profile_indicator;
    GtkWidget *status_indicator;
    GtkWidget *nav_buttons[KN_NAV_COUNT];

    bool updating_nav;
    bool has_active_profile;
    KnProfile active_profile;
    char current_route[32];
    bool showing_quiz;

    KnGameManager game_manager;
} KnUi;

/* Forward declarations */
static void kn_ui_navigate(KnUi *ui, const char *route);
static void kn_ui_show_onboarding(KnUi *ui);
static void kn_ui_replace_page(KnUi *ui, GtkWidget *page, const char *route);
static void kn_ui_apply_text_size(KnUi *ui, int learner_override);
static void kn_ui_save_active_profile(KnUi *ui);
static void kn_ui_sync_profile_label(KnUi *ui);
static void kn_ui_set_footer(KnUi *ui, const char *text);
static GtkWidget *kn_ui_build_home(KnUi *ui);
static GtkWidget *kn_ui_build_profiles(KnUi *ui);
static GtkWidget *kn_ui_build_lessons(KnUi *ui);
static GtkWidget *kn_ui_build_parents(KnUi *ui);
static GtkWidget *kn_ui_build_games(KnUi *ui);
static GtkWidget *kn_ui_build_settings(KnUi *ui);
static void kn_ui_open_lesson(KnUi *ui, const char *template_id, const char *lesson_id);

/* ------------------------------------------------------------------------- */
/* Small widget helpers                                                      */
/* ------------------------------------------------------------------------- */

static GtkWidget *kn_label(const char *text, const char *css_name, bool wrap) {
    GtkWidget *w = gtk_label_new(text != NULL ? text : "");
    gtk_label_set_xalign(GTK_LABEL(w), 0.0f);
    gtk_label_set_wrap(GTK_LABEL(w), wrap);
    if (css_name != NULL) {
        gtk_widget_set_name(w, css_name);
    }
    return w;
}

static GtkWidget *kn_panel(void) {
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_name(box, "panel");
    gtk_widget_set_margin_top(box, 18);
    gtk_widget_set_margin_bottom(box, 18);
    gtk_widget_set_margin_start(box, 20);
    gtk_widget_set_margin_end(box, 20);
    return box;
}

static GtkWidget *kn_button(const char *label, bool primary) {
    GtkWidget *b = gtk_button_new_with_label(label);
    if (primary) {
        gtk_widget_set_name(b, "primary");
    }
    return b;
}

static GtkWidget *kn_heading(const char *title, const char *subtitle) {
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_box_append(GTK_BOX(box), kn_label(title, "pageTitle", true));
    if (subtitle != NULL && subtitle[0] != '\0') {
        gtk_box_append(GTK_BOX(box), kn_label(subtitle, "muted", true));
    }
    return box;
}

static GtkWidget *kn_page_base(GtkWidget **out_content) {
    GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    GtkWidget *content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_margin_top(page, 8);
    gtk_widget_set_margin_bottom(page, 8);
    gtk_widget_set_margin_start(page, 8);
    gtk_widget_set_margin_end(page, 8);
    gtk_widget_set_vexpand(content, TRUE);
    gtk_box_append(GTK_BOX(page), content);
    *out_content = content;
    return page;
}

static GtkWidget *kn_scrolled(GtkWidget *child, bool vexpand) {
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    if (child != NULL) {
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), child);
    }
    if (vexpand) {
        gtk_widget_set_vexpand(sw, TRUE);
    }
    return sw;
}

static GtkWidget *kn_grade_dropdown(bool include_all) {
    const char *items[KN_GRADE_COUNT + 2];
    size_t i;
    items[0] = "All grade bands";
    {
        const char *const *bands = kn_grade_bands();
        for (i = 0U; i < KN_GRADE_COUNT; i++) {
            items[i + 1U] = bands[i];
        }
    }
    items[KN_GRADE_COUNT + 1U] = NULL;
    return gtk_drop_down_new_from_strings(items + (include_all ? 0U : 1U));
}

static void kn_show_alert(KnUi *ui, const char *title, const char *detail) {
    GtkAlertDialog *dlg = gtk_alert_dialog_new("%s", title != NULL ? title : "Notice");
    gtk_alert_dialog_set_modal(dlg, TRUE);
    if (detail != NULL && detail[0] != '\0') {
        gtk_alert_dialog_set_detail(dlg, detail);
    }
    gtk_alert_dialog_show(dlg, GTK_WINDOW(ui->window));
    g_object_unref(dlg);
}

static void kn_box_clear(GtkBox *box) {
    GtkWidget *child = gtk_widget_get_first_child(GTK_WIDGET(box));
    while (child != NULL) {
        GtkWidget *next = gtk_widget_get_next_sibling(child);
        gtk_box_remove(box, child);
        child = next;
    }
}

static void kn_list_box_clear(GtkListBox *listbox) {
    GtkWidget *child = gtk_widget_get_first_child(GTK_WIDGET(listbox));
    while (child != NULL) {
        GtkWidget *next = gtk_widget_get_next_sibling(child);
        gtk_list_box_remove(listbox, child);
        child = next;
    }
}

/* ------------------------------------------------------------------------- */
/* Profile state & settings                                                  */
/* ------------------------------------------------------------------------- */

static void kn_ui_sync_profile_label(KnUi *ui) {
    char text[KN_MAX_NAME + 96];
    if (ui->has_active_profile) {
        (void)kn_snprintf(text, sizeof(text), "Learner: %s • %s",
                          ui->active_profile.name, ui->active_profile.grade_band);
    } else {
        (void)kn_snprintf(text, sizeof(text), "Learner: not selected");
    }
    gtk_label_set_text(GTK_LABEL(ui->profile_indicator), text);
}

static void kn_ui_apply_reduce_motion(KnUi *ui) {
    if (ui->app->settings.reduce_motion) {
        gtk_widget_add_css_class(ui->window, "reduce-motion");
    } else {
        gtk_widget_remove_css_class(ui->window, "reduce-motion");
    }
}

static void kn_ui_apply_text_size(KnUi *ui, int learner_override) {
    bool large = ui->app->settings.large_text;
    if (ui->has_active_profile) {
        if (learner_override >= 0) {
            large = learner_override != 0;
        } else {
            bool profile_large = large;
            KnError err;
            kn_error_clear(&err);
            if (kn_settings_profile_get_bool(&ui->app->db, ui->active_profile.id, "large_text",
                                             ui->app->settings.large_text, &profile_large, &err)) {
                large = profile_large;
            }
        }
    }
    if (large) {
        gtk_widget_add_css_class(ui->window, "large-text");
    } else {
        gtk_widget_remove_css_class(ui->window, "large-text");
    }
    kn_ui_apply_reduce_motion(ui);
}

static bool kn_ui_save_settings(KnUi *ui) {
    KnError err;
    if (ui->has_active_profile) {
        (void)kn_snprintf(ui->app->settings.active_profile_id,
                          sizeof(ui->app->settings.active_profile_id), "%s", ui->active_profile.id);
    } else {
        ui->app->settings.active_profile_id[0] = '\0';
    }
    kn_error_clear(&err);
    if (!kn_settings_save(ui->app->paths.settings_path, &ui->app->settings, &err)) {
        gtk_label_set_text(GTK_LABEL(ui->status_indicator), err.message);
        return false;
    }
    kn_ui_apply_text_size(ui, -1);
    return true;
}

static void kn_ui_save_active_profile(KnUi *ui) {
    (void)kn_ui_save_settings(ui);
    kn_ui_sync_profile_label(ui);
}

static void kn_ui_set_active_profile(KnUi *ui, const KnProfile *profile) {
    if (profile != NULL) {
        ui->active_profile = *profile;
        ui->has_active_profile = true;
        (void)kn_snprintf(ui->app->active_profile_id, sizeof(ui->app->active_profile_id), "%s", profile->id);
    } else {
        memset(&ui->active_profile, 0, sizeof(ui->active_profile));
        ui->has_active_profile = false;
        ui->app->active_profile_id[0] = '\0';
    }
    kn_ui_sync_profile_label(ui);
}

static void kn_ui_set_footer(KnUi *ui, const char *text) {
    gtk_label_set_text(GTK_LABEL(ui->footer), text != NULL ? text : "");
}

static void kn_ui_replace_page(KnUi *ui, GtkWidget *page, const char *route) {
    size_t i;
    kn_box_clear(GTK_BOX(ui->page_box));
    gtk_box_append(GTK_BOX(ui->page_box), page);
    (void)kn_snprintf(ui->current_route, sizeof(ui->current_route), "%s", route);
    ui->showing_quiz = false;
    ui->updating_nav = true;
    for (i = 0U; i < KN_NAV_COUNT; i++) {
        bool active = strcmp(KN_NAV_ITEMS[i].route, route) == 0;
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui->nav_buttons[i]), active);
    }
    ui->updating_nav = false;
}

static void kn_ui_set_nav_buttons(KnUi *ui, const char *route) {
    size_t i;
    ui->updating_nav = true;
    for (i = 0U; i < KN_NAV_COUNT; i++) {
        bool active = strcmp(KN_NAV_ITEMS[i].route, route) == 0;
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui->nav_buttons[i]), active);
    }
    ui->updating_nav = false;
}

static void kn_ui_navigate(KnUi *ui, const char *route) {
    GtkWidget *page = NULL;
    if (!ui->has_active_profile && strcmp(route, "profiles") != 0) {
        kn_ui_show_onboarding(ui);
        return;
    }
    if (strcmp(route, "home") == 0) {
        page = kn_ui_build_home(ui);
    } else if (strcmp(route, "lessons") == 0) {
        page = kn_ui_build_lessons(ui);
    } else if (strcmp(route, "profiles") == 0) {
        page = kn_ui_build_profiles(ui);
    } else if (strcmp(route, "parents") == 0) {
        page = kn_ui_build_parents(ui);
    } else if (strcmp(route, "games") == 0) {
        page = kn_ui_build_games(ui);
    } else if (strcmp(route, "settings") == 0) {
        page = kn_ui_build_settings(ui);
    } else {
        page = kn_ui_build_home(ui);
    }
    gtk_widget_set_visible(ui->sidebar, TRUE);
    kn_ui_replace_page(ui, page, route);
}

static void kn_ui_on_nav_clicked(GtkButton *button, gpointer user_data) {
    KnUi *ui = (KnUi *)user_data;
    size_t i;
    if (ui->updating_nav) {
        return;
    }
    for (i = 0U; i < KN_NAV_COUNT; i++) {
        if (ui->nav_buttons[i] == GTK_WIDGET(button)) {
            kn_ui_navigate(ui, KN_NAV_ITEMS[i].route);
            return;
        }
    }
}

/* ------------------------------------------------------------------------- */
/* Onboarding                                                                */
/* ------------------------------------------------------------------------- */

typedef struct {
    KnUi *ui;
    GtkWidget *name_entry;
    GtkWidget *grade_drop;
    GtkWidget *error_label;
} KnOnboardData;

static void kn_ui_finish_onboarding(KnUi *ui, KnOnboardData *od) {
    KnProfile created;
    KnError err;
    const char *name = gtk_editable_get_text(GTK_EDITABLE(od->name_entry));
    guint sel = gtk_drop_down_get_selected(GTK_DROP_DOWN(od->grade_drop));
    const char *const *bands = kn_grade_bands();
    const char *grade = (sel < KN_GRADE_COUNT) ? bands[sel] : bands[0];
    kn_error_clear(&err);
    if (!kn_profile_create(&ui->app->db, name, grade, NULL, &created, &err)) {
        gtk_label_set_text(GTK_LABEL(od->error_label), err.message);
        return;
    }
    kn_ui_set_active_profile(ui, &created);
    kn_ui_save_active_profile(ui);
    kn_ui_navigate(ui, "home");
}

static void kn_ui_on_onboard_clicked(GtkButton *btn, gpointer user_data) {
    KnOnboardData *od = (KnOnboardData *)user_data;
    (void)btn;
    kn_ui_finish_onboarding(od->ui, od);
}

static void kn_ui_on_onboard_activate(GtkEntry *entry, gpointer user_data) {
    KnOnboardData *od = (KnOnboardData *)user_data;
    (void)entry;
    kn_ui_finish_onboarding(od->ui, od);
}

static void kn_ui_show_onboarding(KnUi *ui) {
    KnOnboardData *od;
    GtkWidget *page;
    GtkWidget *content;
    GtkWidget *panel;
    GtkWidget *grid;
    GtkWidget *label_name;
    GtkWidget *label_grade;
    GtkWidget *btn;
    GtkWidget *center_box;
    GtkWidget *page_widget;

    gtk_widget_set_visible(ui->sidebar, FALSE);
    page = kn_page_base(&content);
    gtk_widget_set_vexpand(page, TRUE);

    center_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 16);
    gtk_widget_set_valign(center_box, GTK_ALIGN_CENTER);
    gtk_widget_set_vexpand(center_box, TRUE);
    gtk_widget_set_size_request(center_box, 460, -1);
    gtk_widget_set_halign(center_box, GTK_ALIGN_CENTER);

    gtk_box_append(GTK_BOX(center_box),
                   kn_heading("Welcome to KidNet!", "Let’s make a learner profile to get started."));

    panel = kn_panel();
    grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 10);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 12);

    label_name = kn_label("Name", NULL, false);
    label_grade = kn_label("Grade band", NULL, false);
    od = (KnOnboardData *)calloc(1U, sizeof(*od));
    if (od == NULL) {
        kn_ui_replace_page(ui, page, "oobe");
        return;
    }
    od->ui = ui;
    od->name_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(od->name_entry), "Learner name");
    gtk_widget_set_hexpand(od->name_entry, TRUE);
    od->grade_drop = kn_grade_dropdown(false);

    gtk_grid_attach(GTK_GRID(grid), label_name, 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), od->name_entry, 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), label_grade, 0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), od->grade_drop, 1, 1, 1, 1);
    gtk_box_append(GTK_BOX(panel), grid);
    gtk_box_append(GTK_BOX(center_box), panel);

    od->error_label = kn_label("", "errorText", true);
    gtk_widget_set_halign(od->error_label, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(center_box), od->error_label);

    btn = kn_button("Create learner profile", true);
    gtk_widget_set_halign(btn, GTK_ALIGN_CENTER);
    g_signal_connect(btn, "clicked", G_CALLBACK(kn_ui_on_onboard_clicked), od);
    g_signal_connect(od->name_entry, "activate", G_CALLBACK(kn_ui_on_onboard_activate), od);
    gtk_box_append(GTK_BOX(center_box), btn);

    gtk_box_append(GTK_BOX(content), center_box);

    /* Attach od to page so it is freed when the page is destroyed. */
    page_widget = page;
    g_object_set_data_full(G_OBJECT(page_widget), "onboard-data", od, free);
    kn_ui_replace_page(ui, page_widget, "oobe");
    gtk_widget_grab_focus(od->name_entry);
}

/* ------------------------------------------------------------------------- */
/* Home page                                                                 */
/* ------------------------------------------------------------------------- */

typedef struct {
    KnUi *ui;
    const char *route;
} KnTileCtx;

static void kn_ui_on_tile_clicked(GtkButton *b, gpointer user_data) {
    KnTileCtx *ctx = (KnTileCtx *)user_data;
    (void)b;
    kn_ui_navigate(ctx->ui, ctx->route);
}

static GtkWidget *kn_ui_build_home(KnUi *ui) {
    GtkWidget *content;
    GtkWidget *page = kn_page_base(&content);
    char greeting[KN_MAX_NAME + 64];
    char summary_text[96];
    GtkWidget *banner_box;
    GtkWidget *banner_art;
    GtkWidget *banner_text;
    GtkWidget *tiles;
    size_t completed_count = 0U;
    KnError err;
    size_t i;

    (void)kn_snprintf(greeting, sizeof(greeting), "Hi, %s!",
                      ui->has_active_profile ? ui->active_profile.name : "there");
    gtk_box_append(GTK_BOX(content),
                   kn_heading(greeting, "Pick a place to explore. Your learning stays on this device."));

    banner_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_name(banner_box, "homeArt");
    gtk_widget_set_size_request(banner_box, -1, 190);

    banner_art = NULL;
    if (ui->app->paths.banner_path[0] != '\0' && kn_path_is_file(ui->app->paths.banner_path)) {
        banner_art = gtk_picture_new_for_filename(ui->app->paths.banner_path);
        gtk_picture_set_content_fit(GTK_PICTURE(banner_art), GTK_CONTENT_FIT_COVER);
        gtk_picture_set_can_shrink(GTK_PICTURE(banner_art), TRUE);
        gtk_widget_set_vexpand(banner_art, TRUE);
        gtk_widget_set_hexpand(banner_art, TRUE);
        gtk_widget_set_size_request(banner_art, -1, 190);
    }

    banner_text = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_valign(banner_text, GTK_ALIGN_END);
    gtk_widget_set_margin_top(banner_text, 16);
    gtk_widget_set_margin_bottom(banner_text, 16);
    gtk_widget_set_margin_start(banner_text, 22);
    gtk_widget_set_margin_end(banner_text, 22);

    {
        GtkWidget *t = kn_label("Your learning world", "bannerTitle", true);
        GtkWidget *s = kn_label("Big discoveries start with one little step.", "bannerMuted", true);
        gtk_box_append(GTK_BOX(banner_text), t);
        gtk_box_append(GTK_BOX(banner_text), s);
    }

    if (banner_art != NULL) {
        GtkWidget *overlay = gtk_overlay_new();
        gtk_overlay_set_child(GTK_OVERLAY(overlay), banner_art);
        gtk_overlay_add_overlay(GTK_OVERLAY(overlay), banner_text);
        gtk_widget_set_vexpand(overlay, TRUE);
        gtk_box_append(GTK_BOX(banner_box), overlay);
    } else {
        gtk_widget_set_name(banner_box, "homeArtFallback");
        gtk_box_append(GTK_BOX(banner_box), banner_text);
    }

    gtk_box_append(GTK_BOX(content), banner_box);
    gtk_box_append(GTK_BOX(content), gtk_box_new(GTK_ORIENTATION_VERTICAL, 8));

    tiles = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    {
        static const struct { const char *icon; const char *title; const char *caption; const char *route; } dests[3] = {
            { "📚", "Lessons", "Find something\nnew to learn.", "lessons" },
            { "☺", "Learners", "Choose a learner\nprofile.", "profiles" },
            { "♡", "Grown-ups", "Screen-time\ncontrols.", "parents" }
        };
        for (i = 0U; i < 3U; i++) {
            char label_text[256];
            GtkWidget *tile;
            KnTileCtx *ctx;
            (void)kn_snprintf(label_text, sizeof(label_text), "%s\n%s\n%s",
                              dests[i].icon, dests[i].title, dests[i].caption);
            tile = gtk_button_new_with_label(label_text);
            gtk_widget_set_name(tile, "homeTile");
            gtk_widget_set_hexpand(tile, TRUE);
            gtk_widget_set_vexpand(tile, TRUE);
            gtk_widget_set_size_request(tile, -1, 140);
            ctx = (KnTileCtx *)calloc(1U, sizeof(*ctx));
            if (ctx != NULL) {
                ctx->ui = ui;
                ctx->route = dests[i].route;
                g_object_set_data_full(G_OBJECT(tile), "tile-ctx", ctx, free);
                g_signal_connect(tile, "clicked", G_CALLBACK(kn_ui_on_tile_clicked), ctx);
            }
            gtk_box_append(GTK_BOX(tiles), tile);
        }
    }
    gtk_box_append(GTK_BOX(content), tiles);
    {
        GtkWidget *spacer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        gtk_widget_set_vexpand(spacer, TRUE);
        gtk_box_append(GTK_BOX(content), spacer);
    }

    kn_error_clear(&err);
    if (ui->has_active_profile) {
        (void)kn_progress_completed(&ui->app->db, ui->active_profile.id, NULL, 0U, &completed_count, &err);
    }
    (void)kn_snprintf(summary_text, sizeof(summary_text), "Lessons completed: %zu", completed_count);
    {
        GtkWidget *panel = kn_panel();
        gtk_box_append(GTK_BOX(panel), kn_label(summary_text, "sectionTitle", true));
        gtk_box_append(GTK_BOX(content), panel);
    }
    kn_ui_set_footer(ui, "Offline-first learning • No account or internet required");
    return page;
}

/* ------------------------------------------------------------------------- */
/* Profiles page + Add/Edit dialog + Delete confirmation                     */
/* ------------------------------------------------------------------------- */

typedef struct {
    KnUi *ui;
    GtkWidget *win;
    GtkWidget *name_entry;
    GtkWidget *grade_drop;
    GtkWidget *error_label;
    char existing_id[KN_MAX_ID];
    bool is_edit;
} KnProfileDialogCtx;

static void kn_profile_dialog_destroy_ctx(gpointer data) {
    free(data);
}

static void kn_on_profile_dialog_save(GtkButton *btn, gpointer user_data) {
    KnProfileDialogCtx *ctx = (KnProfileDialogCtx *)user_data;
    (void)btn;
    KnUi *ui = ctx->ui;
    const char *name = gtk_editable_get_text(GTK_EDITABLE(ctx->name_entry));
    guint sel = gtk_drop_down_get_selected(GTK_DROP_DOWN(ctx->grade_drop));
    const char *const *bands = kn_grade_bands();
    const char *grade = (sel < KN_GRADE_COUNT) ? bands[sel] : bands[0];
    KnError err;
    bool ok;
    kn_error_clear(&err);

    if (ctx->is_edit) {
        KnProfile updated;
        ok = kn_profile_update(&ui->app->db, ctx->existing_id, name, grade, NULL, &updated, &err);
        if (ok && ui->has_active_profile && strcmp(ui->active_profile.id, ctx->existing_id) == 0) {
            kn_ui_set_active_profile(ui, &updated);
        }
    } else {
        KnProfile created;
        ok = kn_profile_create(&ui->app->db, name, grade, NULL, &created, &err);
    }
    if (!ok) {
        gtk_label_set_text(GTK_LABEL(ctx->error_label), err.message);
        if (!ctx->is_edit && strstr(err.message, "cannot be empty") != NULL) {
            kn_show_alert(ui, "Name required", "Enter a learner name.");
        }
        return;
    }
    gtk_window_destroy(GTK_WINDOW(ctx->win));
    kn_ui_navigate(ui, "profiles");
}

static void kn_on_profile_dialog_cancel(GtkButton *btn, gpointer user_data) {
    KnProfileDialogCtx *ctx = (KnProfileDialogCtx *)user_data;
    (void)btn;
    gtk_window_destroy(GTK_WINDOW(ctx->win));
}

static void kn_ui_open_profile_dialog(KnUi *ui, const KnProfile *existing) {
    KnProfileDialogCtx *ctx = (KnProfileDialogCtx *)calloc(1U, sizeof(*ctx));
    GtkWidget *win;
    GtkWidget *box;
    GtkWidget *grid;
    GtkWidget *buttons;
    GtkWidget *save_btn;
    GtkWidget *cancel_btn;
    guint i;

    if (ctx == NULL) return;
    win = gtk_window_new();
    box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    grid = gtk_grid_new();
    buttons = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    ctx->ui = ui;
    ctx->win = win;
    ctx->is_edit = existing != NULL;
    if (existing != NULL) {
        (void)kn_snprintf(ctx->existing_id, sizeof(ctx->existing_id), "%s", existing->id);
    }

    gtk_window_set_title(GTK_WINDOW(win), existing != NULL ? "Edit learner" : "Add learner");
    gtk_window_set_transient_for(GTK_WINDOW(win), GTK_WINDOW(ui->window));
    gtk_window_set_modal(GTK_WINDOW(win), TRUE);
    gtk_window_set_destroy_with_parent(GTK_WINDOW(win), TRUE);
    gtk_window_set_default_size(GTK_WINDOW(win), 440, -1);
    gtk_widget_set_margin_top(box, 20);
    gtk_widget_set_margin_bottom(box, 20);
    gtk_widget_set_margin_start(box, 20);
    gtk_widget_set_margin_end(box, 20);

    gtk_grid_set_row_spacing(GTK_GRID(grid), 10);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
    ctx->name_entry = gtk_entry_new();
    gtk_editable_set_text(GTK_EDITABLE(ctx->name_entry), existing != NULL ? existing->name : "");
    gtk_entry_set_placeholder_text(GTK_ENTRY(ctx->name_entry), "Learner name");
    gtk_widget_set_hexpand(ctx->name_entry, TRUE);
    ctx->grade_drop = kn_grade_dropdown(false);
    if (existing != NULL) {
        const char *const *bands = kn_grade_bands();
        for (i = 0U; i < KN_GRADE_COUNT; i++) {
            if (strcmp(bands[i], existing->grade_band) == 0) {
                gtk_drop_down_set_selected(GTK_DROP_DOWN(ctx->grade_drop), i);
                break;
            }
        }
    }

    gtk_grid_attach(GTK_GRID(grid), kn_label("Name", NULL, false), 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), ctx->name_entry, 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), kn_label("Grade band", NULL, false), 0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), ctx->grade_drop, 1, 1, 1, 1);
    gtk_box_append(GTK_BOX(box), grid);

    ctx->error_label = kn_label("", "errorText", true);
    gtk_box_append(GTK_BOX(box), ctx->error_label);

    cancel_btn = kn_button("Cancel", false);
    save_btn = kn_button("Save", true);
    gtk_widget_set_hexpand(buttons, TRUE);
    gtk_widget_set_halign(buttons, GTK_ALIGN_END);
    gtk_box_append(GTK_BOX(buttons), cancel_btn);
    gtk_box_append(GTK_BOX(buttons), save_btn);
    gtk_box_append(GTK_BOX(box), buttons);

    g_signal_connect(save_btn, "clicked", G_CALLBACK(kn_on_profile_dialog_save), ctx);
    g_signal_connect(cancel_btn, "clicked", G_CALLBACK(kn_on_profile_dialog_cancel), ctx);
    g_object_set_data_full(G_OBJECT(win), "profile-dialog-ctx", ctx, kn_profile_dialog_destroy_ctx);

    gtk_window_set_child(GTK_WINDOW(win), box);
    gtk_window_present(GTK_WINDOW(win));
    /* GTK owns the window's lifetime once presented; it is finalized when
     * destroyed (by Save, Cancel, close button, or parent close). Do not
     * unref here or after gtk_window_destroy. */
    gtk_widget_grab_focus(ctx->name_entry);
}

typedef struct {
    KnUi *ui;
    char profile_id[KN_MAX_ID];
} KnDeleteAsyncCtx;

static void kn_on_delete_chosen(GObject *source, GAsyncResult *res, gpointer user_data) {
    GtkAlertDialog *dlg = GTK_ALERT_DIALOG(source);
    KnDeleteAsyncCtx *ctx = (KnDeleteAsyncCtx *)user_data;
    KnUi *ui = ctx->ui;
    int choice;
    GError *gerr = NULL;
    KnError err;
    KnProfileList list;

    choice = gtk_alert_dialog_choose_finish(dlg, res, &gerr);
    if (gerr != NULL) {
        g_error_free(gerr);
        g_free(ctx);
        return;
    }
    if (choice != 1) {
        g_free(ctx);
        return;
    }
    kn_error_clear(&err);
    if (!kn_profile_delete(&ui->app->db, ctx->profile_id, &err)) {
        kn_show_alert(ui, "Could not delete learner", err.message);
        g_free(ctx);
        return;
    }
    if (ui->has_active_profile && strcmp(ui->active_profile.id, ctx->profile_id) == 0) {
        kn_ui_set_active_profile(ui, NULL);
        (void)kn_ui_save_settings(ui);
    }
    kn_profile_list(&ui->app->db, &list, &err);
    g_free(ctx);
    if (list.count == 0U) {
        kn_ui_show_onboarding(ui);
    } else {
        kn_ui_navigate(ui, "profiles");
    }
}

/* Separate clean action callbacks per button keep data lifetimes simple. */
static void kn_profiles_selected_profile(KnUi *ui, GtkWidget *listbox, KnProfile *out, bool *found) {
    GtkListBoxRow *row = gtk_list_box_get_selected_row(GTK_LIST_BOX(listbox));
    KnError err;
    *found = false;
    if (row == NULL) return;
    {
        int idx = gtk_list_box_row_get_index(row);
        char (*ids)[KN_MAX_ID] = (char (*)[KN_MAX_ID])g_object_get_data(G_OBJECT(listbox), "profile-ids");
        if (ids == NULL || idx < 0 || idx >= (int)G_N_ELEMENTS(((KnProfileList *)0)->items)) return;
        kn_error_clear(&err);
        if (kn_profile_get(&ui->app->db, ids[idx], out, &err)) {
            *found = true;
        }
    }
}

typedef struct {
    KnUi *ui;
    GtkWidget *listbox;
} KnProfilesView;

static void kn_on_profile_add(GtkButton *b, gpointer user_data) {
    KnProfilesView *pv = (KnProfilesView *)user_data;
    (void)b;
    kn_ui_open_profile_dialog(pv->ui, NULL);
}

static void kn_on_profile_edit(GtkButton *b, gpointer user_data) {
    KnProfilesView *pv = (KnProfilesView *)user_data;
    KnProfile p;
    bool found;
    (void)b;
    kn_profiles_selected_profile(pv->ui, pv->listbox, &p, &found);
    if (found) kn_ui_open_profile_dialog(pv->ui, &p);
}

static void kn_on_profile_use(GtkButton *b, gpointer user_data) {
    KnProfilesView *pv = (KnProfilesView *)user_data;
    KnProfile p;
    bool found;
    (void)b;
    kn_profiles_selected_profile(pv->ui, pv->listbox, &p, &found);
    if (!found) return;
    kn_ui_set_active_profile(pv->ui, &p);
    kn_ui_save_active_profile(pv->ui);
    kn_ui_navigate(pv->ui, "home");
}

static void kn_on_profile_delete(GtkButton *b, gpointer user_data) {
    KnProfilesView *pv = (KnProfilesView *)user_data;
    KnUi *ui = pv->ui;
    KnProfile p;
    bool found;
    KnDeleteAsyncCtx *ctx;
    GtkAlertDialog *dlg;
    static const char *const buttons[] = { "No", "Yes", NULL };
    (void)b;

    kn_profiles_selected_profile(ui, pv->listbox, &p, &found);
    if (!found) return;

    dlg = gtk_alert_dialog_new("Delete learner?");
    gtk_alert_dialog_set_modal(dlg, TRUE);
    {
        char detail[KN_MAX_NAME + 128];
        (void)kn_snprintf(detail, sizeof(detail), "Delete %s and this profile’s saved progress?", p.name);
        gtk_alert_dialog_set_detail(dlg, detail);
    }
    gtk_alert_dialog_set_buttons(dlg, buttons);
    gtk_alert_dialog_set_cancel_button(dlg, 0);
    gtk_alert_dialog_set_default_button(dlg, 1);

    ctx = (KnDeleteAsyncCtx *)g_new0(KnDeleteAsyncCtx, 1);
    ctx->ui = ui;
    (void)kn_snprintf(ctx->profile_id, sizeof(ctx->profile_id), "%s", p.id);
    gtk_alert_dialog_choose(dlg, GTK_WINDOW(ui->window), NULL, kn_on_delete_chosen, ctx);
    g_object_unref(dlg);
}

static GtkWidget *kn_ui_build_profiles(KnUi *ui) {
    GtkWidget *content;
    GtkWidget *page = kn_page_base(&content);
    KnProfileList list;
    KnError err;
    GtkWidget *listbox = gtk_list_box_new();
    char (*ids)[KN_MAX_ID];
    GtkWidget *grid = gtk_grid_new();
    GtkWidget *add_btn;
    GtkWidget *edit_btn;
    GtkWidget *use_btn;
    GtkWidget *remove_btn;
    KnProfilesView *pv;
    size_t i;
    char footer[64];

    kn_error_clear(&err);
    kn_profile_list(&ui->app->db, &list, &err);

    gtk_box_append(GTK_BOX(content),
                   kn_heading("Learner profiles", "Local profiles keep each learner’s settings and progress separate."));

    ids = (char (*)[KN_MAX_ID])calloc(G_N_ELEMENTS(list.items), sizeof(*ids));
    if (ids != NULL) {
        for (i = 0U; i < list.count && i < G_N_ELEMENTS(list.items); i++) {
            char text[KN_MAX_NAME + 96];
            GtkWidget *row_label;
            GtkWidget *row;
            (void)kn_snprintf(ids[i], KN_MAX_ID, "%s", list.items[i].id);
            (void)kn_snprintf(text, sizeof(text), "%s   •   %s",
                              list.items[i].name, list.items[i].grade_band);
            row_label = kn_label(text, NULL, true);
            gtk_widget_set_margin_top(row_label, 4);
            gtk_widget_set_margin_bottom(row_label, 4);
            row = gtk_list_box_row_new();
            gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), row_label);
            gtk_list_box_append(GTK_LIST_BOX(listbox), row);
            if (ui->has_active_profile && strcmp(list.items[i].id, ui->active_profile.id) == 0) {
                gtk_list_box_select_row(GTK_LIST_BOX(listbox), GTK_LIST_BOX_ROW(row));
            }
        }
        g_object_set_data_full(G_OBJECT(listbox), "profile-ids", ids, free);
    }

    gtk_box_append(GTK_BOX(content), kn_scrolled(listbox, true));

    pv = (KnProfilesView *)calloc(1U, sizeof(*pv));
    if (pv != NULL) {
        pv->ui = ui;
        pv->listbox = listbox;
    }

    gtk_grid_set_row_spacing(GTK_GRID(grid), 10);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 10);
    add_btn = kn_button("Add learner", false);
    edit_btn = kn_button("Edit selected", false);
    use_btn = kn_button("Use selected", true);
    remove_btn = kn_button("Delete selected", false);

    gtk_grid_attach(GTK_GRID(grid), add_btn, 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), edit_btn, 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), use_btn, 0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), remove_btn, 1, 1, 1, 1);

    if (pv != NULL) {
        g_signal_connect(add_btn, "clicked", G_CALLBACK(kn_on_profile_add), pv);
        g_signal_connect(edit_btn, "clicked", G_CALLBACK(kn_on_profile_edit), pv);
        g_signal_connect(use_btn, "clicked", G_CALLBACK(kn_on_profile_use), pv);
        g_signal_connect(remove_btn, "clicked", G_CALLBACK(kn_on_profile_delete), pv);
        g_object_set_data_full(G_OBJECT(grid), "profiles-view", pv, free);
    }

    gtk_box_append(GTK_BOX(content), grid);
    (void)kn_snprintf(footer, sizeof(footer), "%zu profile(s) stored locally", list.count);
    kn_ui_set_footer(ui, footer);
    return page;
}

/* ------------------------------------------------------------------------- */
/* Lessons page                                                              */
/* ------------------------------------------------------------------------- */

typedef struct {
    char template_id[KN_MAX_ID];
    char lesson_id[KN_MAX_ID];
} KnLessonRowRef;

typedef struct {
    KnUi *ui;
    GtkWidget *grade_drop;
    GtkWidget *subject_drop;
    GtkWidget *listbox;
    char subjects[KN_MAX_TEMPLATES][KN_MAX_NAME];
    size_t subject_count;
    KnLessonRowRef *rows;
    size_t row_count;
    size_t row_capacity;
} KnLessonsView;

static void kn_lessons_view_free(gpointer data) {
    KnLessonsView *lv = (KnLessonsView *)data;
    if (lv == NULL) return;
    free(lv->rows);
    free(lv);
}

static bool kn_str_in_sorted(char items[][KN_MAX_NAME], size_t count, const char *s) {
    size_t i;
    for (i = 0U; i < count; i++) {
        if (strcmp(items[i], s) == 0) return true;
        if (strcmp(items[i], s) > 0) return false;
    }
    return false;
}

static void kn_lessons_refill(KnLessonsView *lv) {
    KnUi *ui = lv->ui;
    guint grade_sel = gtk_drop_down_get_selected(GTK_DROP_DOWN(lv->grade_drop));
    guint subj_sel = gtk_drop_down_get_selected(GTK_DROP_DOWN(lv->subject_drop));
    const char *grade_filter = grade_sel == 0U ? "" : kn_grade_bands()[grade_sel - 1U];
    const char *subj_filter = (subj_sel == 0U || subj_sel > lv->subject_count) ? "" : lv->subjects[subj_sel - 1U];
    size_t t;
    int idx = 0;

    kn_list_box_clear(GTK_LIST_BOX(lv->listbox));
    free(lv->rows);
    lv->rows = NULL;
    lv->row_count = 0U;
    lv->row_capacity = 0U;

    for (t = 0U; t < ui->app->content.count; t++) {
        const KnTemplate *tpl = ui->app->content.items[t];
        size_t l;
        if (grade_filter[0] != '\0' && strcmp(tpl->grade_band, grade_filter) != 0) continue;
        if (subj_filter[0] != '\0' && strcmp(tpl->subject, subj_filter) != 0) continue;
        for (l = 0U; l < tpl->lesson_count; l++) {
            const KnLesson *lesson = &tpl->lessons[l];
            bool completed = false;
            char text[KN_MAX_TEXT + KN_MAX_NAME + 128];
            char mark[8];
            GtkWidget *label;
            GtkWidget *row;
            if (ui->has_active_profile) {
                KnError err;
                kn_progress_is_completed(&ui->app->db, ui->active_profile.id, lesson->id, &completed, &err);
            }
            (void)kn_snprintf(mark, sizeof(mark), "%s", completed ? "✓" : "○");
            (void)kn_snprintf(text, sizeof(text), "%s   %s     —     %s · %s · %s",
                              mark, lesson->title, tpl->subject, tpl->grade_band, lesson->difficulty);
            label = kn_label(text, NULL, true);
            gtk_widget_set_margin_top(label, 4);
            gtk_widget_set_margin_bottom(label, 4);
            row = gtk_list_box_row_new();
            gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), label);
            gtk_list_box_append(GTK_LIST_BOX(lv->listbox), row);

            if (lv->row_count >= lv->row_capacity) {
                size_t new_cap = lv->row_capacity == 0U ? 32U : lv->row_capacity * 2U;
                KnLessonRowRef *grown = (KnLessonRowRef *)realloc(lv->rows, new_cap * sizeof(KnLessonRowRef));
                if (grown != NULL) {
                    lv->rows = grown;
                    lv->row_capacity = new_cap;
                }
            }
            if (lv->row_count < lv->row_capacity) {
                (void)kn_snprintf(lv->rows[lv->row_count].template_id, KN_MAX_ID, "%s", tpl->template_id);
                (void)kn_snprintf(lv->rows[lv->row_count].lesson_id, KN_MAX_ID, "%s", lesson->id);
                lv->row_count++;
            }
            idx++;
        }
    }
    (void)idx;
    if (gtk_list_box_get_row_at_index(GTK_LIST_BOX(lv->listbox), 0) != NULL) {
        gtk_list_box_select_row(GTK_LIST_BOX(lv->listbox), gtk_list_box_get_row_at_index(GTK_LIST_BOX(lv->listbox), 0));
    }
}

static void kn_on_lessons_filter_changed(GObject *obj, GParamSpec *pspec, gpointer user_data) {
    KnLessonsView *lv = (KnLessonsView *)user_data;
    (void)obj;
    (void)pspec;
    kn_lessons_refill(lv);
}

static void kn_ui_open_selected_lesson(KnLessonsView *lv) {
    GtkListBoxRow *row = gtk_list_box_get_selected_row(GTK_LIST_BOX(lv->listbox));
    int idx;
    if (row == NULL) return;
    idx = gtk_list_box_row_get_index(row);
    if (idx < 0 || (size_t)idx >= lv->row_count) return;
    kn_ui_open_lesson(lv->ui, lv->rows[idx].template_id, lv->rows[idx].lesson_id);
}

static void kn_on_lesson_open_clicked(GtkButton *b, gpointer user_data) {
    (void)b;
    kn_ui_open_selected_lesson((KnLessonsView *)user_data);
}

static void kn_on_lesson_row_activated(GtkListBox *lb, GtkListBoxRow *row, gpointer user_data) {
    KnLessonsView *lv = (KnLessonsView *)user_data;
    int idx;
    (void)lb;
    if (row == NULL) return;
    idx = gtk_list_box_row_get_index(row);
    if (idx < 0 || (size_t)idx >= lv->row_count) return;
    kn_ui_open_lesson(lv->ui, lv->rows[idx].template_id, lv->rows[idx].lesson_id);
}

static GtkWidget *kn_ui_build_lessons(KnUi *ui) {
    GtkWidget *content;
    GtkWidget *page = kn_page_base(&content);
    KnLessonsView *lv;
    GtkWidget *filters = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *open_btn;
    GtkWidget *spacer;
    size_t total_lessons = 0U;
    size_t t;
    char footer[64];

    lv = (KnLessonsView *)calloc(1U, sizeof(*lv));
    if (lv == NULL) return page;
    lv->ui = ui;

    gtk_box_append(GTK_BOX(content),
                   kn_heading("Lesson library", "Choose a lesson. Completed lessons are marked in your profile."));

    lv->grade_drop = kn_grade_dropdown(true);
    /* Sorted unique subjects */
    for (t = 0U; t < ui->app->content.count; t++) {
        const char *subj = ui->app->content.items[t]->subject;
        if (!kn_str_in_sorted(lv->subjects, lv->subject_count, subj) && lv->subject_count < KN_MAX_TEMPLATES) {
            size_t pos = lv->subject_count;
            while (pos > 0U && strcmp(lv->subjects[pos - 1U], subj) > 0) {
                memcpy(lv->subjects[pos], lv->subjects[pos - 1U], sizeof(lv->subjects[0]));
                pos--;
            }
            (void)kn_snprintf(lv->subjects[pos], sizeof(lv->subjects[0]), "%s", subj);
            lv->subject_count++;
        }
    }
    if (lv->subject_count > 0U) {
        const char **strs = (const char **)calloc(lv->subject_count + 2U, sizeof(const char *));
        if (strs != NULL) {
            strs[0] = "All subjects";
            for (t = 0U; t < lv->subject_count; t++) strs[t + 1U] = lv->subjects[t];
            strs[lv->subject_count + 1U] = NULL;
            {
                GtkWidget *new_drop = gtk_drop_down_new_from_strings(strs);
                if (new_drop != NULL) {
                    lv->subject_drop = new_drop;
                }
            }
            free(strs);
        }
    }
    if (lv->subject_drop == NULL) {
        const char *strs[2];
        strs[0] = "All subjects";
        strs[1] = NULL;
        lv->subject_drop = gtk_drop_down_new_from_strings(strs);
    }

    gtk_box_append(GTK_BOX(filters), kn_label("Grade", NULL, false));
    gtk_box_append(GTK_BOX(filters), lv->grade_drop);
    gtk_box_append(GTK_BOX(filters), kn_label("Subject", NULL, false));
    gtk_box_append(GTK_BOX(filters), lv->subject_drop);
    spacer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_hexpand(spacer, TRUE);
    gtk_box_append(GTK_BOX(filters), spacer);
    gtk_box_append(GTK_BOX(content), filters);

    lv->listbox = gtk_list_box_new();
    gtk_widget_set_vexpand(lv->listbox, TRUE);
    gtk_box_append(GTK_BOX(content), kn_scrolled(lv->listbox, true));

    open_btn = kn_button("Open selected lesson", true);
    gtk_box_append(GTK_BOX(content), open_btn);

    if (ui->app->content.warning[0] != '\0' && ui->app->content.skipped_count > 0U) {
        char warn[600];
        (void)kn_snprintf(warn, sizeof(warn), "Note: %zu invalid lesson file(s) were skipped. %s",
                          ui->app->content.skipped_count, ui->app->content.warning);
        gtk_box_append(GTK_BOX(content), kn_label(warn, "muted", true));
    }

    for (t = 0U; t < ui->app->content.count; t++) {
        total_lessons += ui->app->content.items[t]->lesson_count;
    }

    g_object_set_data_full(G_OBJECT(page), "lessons-view", lv, kn_lessons_view_free);
    g_signal_connect(lv->grade_drop, "notify::selected", G_CALLBACK(kn_on_lessons_filter_changed), lv);
    g_signal_connect(lv->subject_drop, "notify::selected", G_CALLBACK(kn_on_lessons_filter_changed), lv);
    g_signal_connect(open_btn, "clicked", G_CALLBACK(kn_on_lesson_open_clicked), lv);
    g_signal_connect(lv->listbox, "row-activated", G_CALLBACK(kn_on_lesson_row_activated), lv);

    kn_lessons_refill(lv);
    (void)kn_snprintf(footer, sizeof(footer), "%zu lesson(s) available", total_lessons);
    kn_ui_set_footer(ui, footer);
    return page;
}

/* ------------------------------------------------------------------------- */
/* Quiz page                                                                 */
/* ------------------------------------------------------------------------- */

typedef struct {
    GtkWidget *buttons[KN_MAX_ANSWERS];
    size_t button_count;
    char answers[KN_MAX_ANSWERS][KN_MAX_TEXT];
    const char *correct_answer; /* points into KnLesson */
    GtkWidget *feedback_label;
} KnQuizQuestionGroup;

typedef struct {
    KnUi *ui;
    const KnLesson *lesson;
    KnQuizQuestionGroup *groups;
    size_t group_count;
    GtkWidget *result_label;
    GtkWidget *submit_btn;
    int64_t started_epoch;
} KnQuizPageData;

static void kn_quiz_page_free(gpointer data) {
    KnQuizPageData *qd = (KnQuizPageData *)data;
    if (qd == NULL) return;
    free(qd->groups);
    free(qd);
}

typedef struct {
    KnQuizPageData *qd;
    size_t q_index;
    size_t a_index;
} KnChoiceLink;

static void kn_on_quiz_choice_clicked(GtkButton *btn, gpointer user_data) {
    KnChoiceLink *link = (KnChoiceLink *)user_data;
    KnQuizQuestionGroup *g;
    size_t j;
    (void)btn;
    if (link == NULL || link->qd == NULL) return;
    g = &link->qd->groups[link->q_index];
    /* Keep radio-style selection: exactly one answer stays selected per question. */
    for (j = 0U; j < g->button_count; j++) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(g->buttons[j]), j == link->a_index);
    }
}

static void kn_on_quiz_check(GtkButton *btn, gpointer user_data) {
    KnQuizPageData *qd = (KnQuizPageData *)user_data;
    KnUi *ui = qd->ui;
    size_t selected[KN_MAX_QUESTIONS];
    size_t i;
    int correct = 0;
    size_t qcount = qd->lesson->question_count;
    (void)btn;

    for (i = 0U; i < qd->group_count; i++) {
        size_t j;
        bool found = false;
        for (j = 0U; j < qd->groups[i].button_count; j++) {
            if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(qd->groups[i].buttons[j]))) {
                selected[i] = j;
                found = true;
                break;
            }
        }
        if (!found) {
            gtk_label_set_text(GTK_LABEL(qd->result_label), "Choose an answer for each question first.");
            return;
        }
    }

    for (i = 0U; i < qd->group_count; i++) {
        KnQuizQuestionGroup *g = &qd->groups[i];
        const char *chosen = g->answers[selected[i]];
        bool is_correct = strcmp(chosen, g->correct_answer) == 0;
        char feedback[KN_MAX_TEXT * 2 + 64];
        size_t j;
        if (is_correct) {
            (void)kn_snprintf(feedback, sizeof(feedback), "Correct! %s", qd->lesson->questions[i].explanation);
            correct++;
        } else {
            (void)kn_snprintf(feedback, sizeof(feedback), "Not quite — the answer is %s. %s",
                              g->correct_answer, qd->lesson->questions[i].explanation);
        }
        gtk_label_set_text(GTK_LABEL(g->feedback_label), feedback);
        for (j = 0U; j < g->button_count; j++) {
            gtk_widget_set_sensitive(g->buttons[j], FALSE);
        }
    }
    (void)qcount;

    if (ui->has_active_profile) {
        KnError err;
        KnAttempt attempt;
        int duration;
        int64_t now_epoch;
        kn_error_clear(&err);
        if (!kn_progress_record(&ui->app->db, ui->active_profile.id, qd->lesson->id,
                                (double)correct, (double)qd->group_count, true, &attempt, &err)) {
            char msg[512];
            (void)kn_snprintf(msg, sizeof(msg), "Could not save your progress: %s", err.message);
            gtk_label_set_text(GTK_LABEL(qd->result_label), msg);
            return;
        }
        now_epoch = kn_utc_now_epoch();
        duration = (now_epoch > qd->started_epoch) ? (int)(now_epoch - qd->started_epoch) : 0;
        kn_parent_record_activity(&ui->app->db, ui->active_profile.id, "lesson_completed", duration, &err);
    }

    {
        char msg[128];
        (void)kn_snprintf(msg, sizeof(msg), "You got %d of %zu correct. Progress saved!",
                          correct, qd->group_count);
        gtk_label_set_text(GTK_LABEL(qd->result_label), msg);
    }
    gtk_widget_set_sensitive(qd->submit_btn, FALSE);
}

static void kn_on_quiz_back(GtkButton *btn, gpointer user_data) {
    KnUi *ui = (KnUi *)user_data;
    (void)btn;
    kn_ui_navigate(ui, "lessons");
}

static GtkWidget *kn_ui_build_quiz(KnUi *ui, const KnTemplate *tpl, const KnLesson *lesson) {
    GtkWidget *content;
    GtkWidget *page = kn_page_base(&content);
    GtkWidget *scroll;
    GtkWidget *questions_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    GtkWidget *actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    KnQuizPageData *qd;
    char subtitle[256];
    size_t i;
    KnError err;

    (void)kn_snprintf(subtitle, sizeof(subtitle), "%s • %s • %s", tpl->subject, tpl->grade_band, lesson->difficulty);
    gtk_box_append(GTK_BOX(content), kn_heading(lesson->title, subtitle));

    qd = (KnQuizPageData *)calloc(1U, sizeof(*qd));
    if (qd == NULL) return page;
    qd->ui = ui;
    qd->lesson = lesson;
    qd->group_count = lesson->question_count;
    qd->started_epoch = kn_utc_now_epoch();
    qd->groups = (KnQuizQuestionGroup *)calloc(qd->group_count > 0U ? qd->group_count : 1U, sizeof(KnQuizQuestionGroup));
    if (qd->groups == NULL) {
        free(qd);
        return page;
    }

    for (i = 0U; i < qd->group_count; i++) {
        const KnQuestion *q = &lesson->questions[i];
        GtkWidget *box = kn_panel();
        GtkWidget *prompt;
        char ptext[KN_MAX_TEXT + 32];
        size_t j;
        KnQuizQuestionGroup *grp = &qd->groups[i];
        grp->correct_answer = q->correct_answer;
        grp->feedback_label = kn_label("", "muted", true);
        (void)kn_snprintf(ptext, sizeof(ptext), "%zu. %s", i + 1U, q->prompt);
        prompt = kn_label(ptext, "sectionTitle", true);
        gtk_box_append(GTK_BOX(box), prompt);
        for (j = 0U; j < q->answer_count && j < KN_MAX_ANSWERS; j++) {
            GtkWidget *b = gtk_toggle_button_new_with_label(q->answers[j]);
            KnChoiceLink *link = (KnChoiceLink *)calloc(1U, sizeof(*link));
            gtk_widget_set_name(b, "choiceButton");
            if (link != NULL) {
                link->qd = qd;
                link->q_index = i;
                link->a_index = j;
                g_object_set_data_full(G_OBJECT(b), "choice-link", link, free);
                g_signal_connect(b, "clicked", G_CALLBACK(kn_on_quiz_choice_clicked), link);
            }
            grp->buttons[grp->button_count] = b;
            if (j < KN_MAX_TEXT) {
                (void)kn_snprintf(grp->answers[j], sizeof(grp->answers[j]), "%s", q->answers[j]);
            }
            grp->button_count++;
            gtk_box_append(GTK_BOX(box), b);
        }
        gtk_box_append(GTK_BOX(box), grp->feedback_label);
        gtk_box_append(GTK_BOX(questions_box), box);
    }

    gtk_widget_set_vexpand(questions_box, TRUE);
    scroll = kn_scrolled(questions_box, true);
    gtk_box_append(GTK_BOX(content), scroll);

    qd->result_label = kn_label("", "sectionTitle", true);
    gtk_box_append(GTK_BOX(content), qd->result_label);

    qd->submit_btn = kn_button("Check my answers", true);
    {
        GtkWidget *back_btn = kn_button("Back to lessons", false);
        g_signal_connect(qd->submit_btn, "clicked", G_CALLBACK(kn_on_quiz_check), qd);
        g_signal_connect(back_btn, "clicked", G_CALLBACK(kn_on_quiz_back), ui);
        gtk_box_append(GTK_BOX(actions), qd->submit_btn);
        gtk_box_append(GTK_BOX(actions), back_btn);
    }
    gtk_box_append(GTK_BOX(content), actions);

    g_object_set_data_full(G_OBJECT(page), "quiz-data", qd, kn_quiz_page_free);

    kn_error_clear(&err);
    if (ui->has_active_profile) {
        kn_parent_record_activity(&ui->app->db, ui->active_profile.id, "lesson_started", 0, &err);
    }
    kn_ui_set_footer(ui, "Take your time. You can try another lesson anytime.");
    return page;
}

static void kn_ui_open_lesson(KnUi *ui, const char *template_id, const char *lesson_id) {
    const KnTemplate *tpl = kn_content_find_template(&ui->app->content, template_id);
    const KnLesson *lesson = kn_content_find_lesson(tpl, lesson_id);
    GtkWidget *quiz_page;
    if (tpl == NULL || lesson == NULL) {
        kn_ui_set_footer(ui, "Lesson could not be found in the loaded content.");
        return;
    }
    quiz_page = kn_ui_build_quiz(ui, tpl, lesson);
    kn_ui_replace_page(ui, quiz_page, "lessons");
    kn_ui_set_nav_buttons(ui, "lessons");
    ui->showing_quiz = true;
}

/* ------------------------------------------------------------------------- */
/* Parents page                                                              */
/* ------------------------------------------------------------------------- */

typedef struct {
    KnUi *ui;
    GtkWidget *enabled_check;
    GtkWidget *limit_spin;
    GtkWidget *message_label;
} KnParentsView;

static void kn_on_parent_policy_save(GtkButton *b, gpointer user_data) {
    KnParentsView *pv = (KnParentsView *)user_data;
    KnUi *ui = pv->ui;
    bool enabled = gtk_check_button_get_active(GTK_CHECK_BUTTON(pv->enabled_check));
    int minutes = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(pv->limit_spin));
    KnScreenTimePolicy policy;
    KnError err;
    char msg[256];
    (void)b;

    if (!ui->has_active_profile) return;
    if (pv->message_label == NULL) return;
    kn_error_clear(&err);
    if (!kn_parent_set_policy(&ui->app->db, ui->active_profile.id, enabled, enabled ? minutes : -1, &policy, &err)) {
        (void)kn_snprintf(msg, sizeof(msg), "Could not save policy: %s", err.message);
        gtk_label_set_text(GTK_LABEL(pv->message_label), msg);
        return;
    }
    if (policy.enabled && policy.daily_limit_minutes >= 0) {
        (void)kn_snprintf(msg, sizeof(msg), "Policy saved • limit %d minutes/day", policy.daily_limit_minutes);
    } else {
        (void)kn_snprintf(msg, sizeof(msg), "Policy saved • no limit");
    }
    gtk_label_set_text(GTK_LABEL(pv->message_label), msg);
}

static void kn_replace_underscores(char *s) {
    size_t i;
    for (i = 0U; s[i] != '\0'; i++) {
        if (s[i] == '_') s[i] = ' ';
    }
}

static GtkWidget *kn_ui_build_parents(KnUi *ui) {
    GtkWidget *content;
    GtkWidget *page = kn_page_base(&content);
    KnScreenTimePolicy policy;
    KnScreenTimeStatus status;
    KnActivityList activity;
    KnParentsView *pv;
    GtkWidget *panel_status;
    GtkWidget *panel_policy;
    GtkWidget *form;
    GtkWidget *spin_row;
    GtkWidget *save_btn;
    GtkWidget *activity_listbox;
    char msg[256];
    KnError err;
    size_t i;

    gtk_box_append(GTK_BOX(content),
                   kn_heading("Grown-ups", "Screen-time policy and recent learning activity for this profile."));

    if (!ui->has_active_profile) {
        gtk_box_append(GTK_BOX(content), kn_label("Choose a learner profile first.", NULL, true));
        return page;
    }

    kn_error_clear(&err);
    if (!kn_parent_get_policy(&ui->app->db, ui->active_profile.id, &policy, &err)) {
        memset(&policy, 0, sizeof(policy));
        policy.daily_limit_minutes = -1;
    }
    if (!kn_parent_status_today(&ui->app->db, ui->active_profile.id, &status, &err)) {
        memset(&status, 0, sizeof(status));
        status.allowed = true;
        status.limit_seconds = -1;
        status.remaining_seconds = -1;
    }

    if (status.remaining_seconds >= 0) {
        (void)kn_snprintf(msg, sizeof(msg), "Used today: %d min • %d min remaining",
                          status.used_seconds / 60, status.remaining_seconds / 60);
    } else {
        (void)kn_snprintf(msg, sizeof(msg), "Used today: %d min • no limit", status.used_seconds / 60);
    }

    panel_status = kn_panel();
    gtk_box_append(GTK_BOX(panel_status), kn_label(msg, NULL, true));
    gtk_box_append(GTK_BOX(content), panel_status);

    panel_policy = kn_panel();
    form = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(form), 10);
    gtk_grid_set_column_spacing(GTK_GRID(form), 12);

    {
        GtkWidget *enabled = gtk_check_button_new_with_label("Enforce a daily screen-time limit");
        GtkWidget *spin = gtk_spin_button_new_with_range(0, 1440, 1);
        int initial_min = (policy.daily_limit_minutes > 0) ? policy.daily_limit_minutes : 45;
        gtk_spin_button_set_value(GTK_SPIN_BUTTON(spin), initial_min);
        gtk_check_button_set_active(GTK_CHECK_BUTTON(enabled), policy.enabled);
        spin_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        gtk_box_append(GTK_BOX(spin_row), spin);
        gtk_box_append(GTK_BOX(spin_row), kn_label("minutes", NULL, false));

        gtk_grid_attach(GTK_GRID(form), enabled, 0, 0, 2, 1);
        gtk_grid_attach(GTK_GRID(form), kn_label("Daily limit", NULL, false), 0, 1, 1, 1);
        gtk_grid_attach(GTK_GRID(form), spin_row, 1, 1, 1, 1);
        gtk_box_append(GTK_BOX(panel_policy), form);

        save_btn = kn_button("Save screen-time policy", true);
        gtk_widget_set_halign(save_btn, GTK_ALIGN_START);
        gtk_box_append(GTK_BOX(panel_policy), save_btn);

        pv = (KnParentsView *)calloc(1U, sizeof(*pv));
        if (pv != NULL) {
            GtkWidget *status_label = gtk_widget_get_first_child(GTK_WIDGET(panel_status));
            pv->ui = ui;
            pv->enabled_check = enabled;
            pv->limit_spin = spin;
            pv->message_label = status_label;
            g_signal_connect(save_btn, "clicked", G_CALLBACK(kn_on_parent_policy_save), pv);
            g_object_set_data_full(G_OBJECT(panel_policy), "parents-view", pv, free);
        }
    }
    gtk_box_append(GTK_BOX(content), panel_policy);

    gtk_box_append(GTK_BOX(content), kn_label("Recent activity", NULL, true));
    activity_listbox = gtk_list_box_new();
    kn_error_clear(&err);
    if (kn_parent_list_activity(&ui->app->db, ui->active_profile.id, 20U, &activity, &err)) {
        for (i = 0U; i < activity.count; i++) {
            const KnActivityEvent *ev = &activity.items[i];
            char type_buf[64];
            char line[256];
            GtkWidget *l;
            GtkWidget *row;
            (void)kn_snprintf(type_buf, sizeof(type_buf), "%s", ev->event_type);
            kn_replace_underscores(type_buf);
            (void)kn_snprintf(line, sizeof(line), "%s   •   %s   •   %ds",
                              ev->occurred_at, type_buf, ev->duration_seconds);
            l = kn_label(line, NULL, true);
            gtk_widget_set_margin_top(l, 3);
            gtk_widget_set_margin_bottom(l, 3);
            row = gtk_list_box_row_new();
            gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), l);
            gtk_list_box_append(GTK_LIST_BOX(activity_listbox), row);
        }
    }
    gtk_box_append(GTK_BOX(content), kn_scrolled(activity_listbox, true));
    return page;
}

/* ------------------------------------------------------------------------- */
/* Games page                                                                */
/* ------------------------------------------------------------------------- */

static GtkWidget *kn_ui_build_games(KnUi *ui) {
    GtkWidget *content;
    GtkWidget *page = kn_page_base(&content);
    KnGameMetadata list[KN_MAX_GAMES];
    size_t count = kn_games_list(&ui->app->games, list, KN_MAX_GAMES);
    size_t i;

    gtk_box_append(GTK_BOX(content), kn_heading("Games", "Game entries appear here when a game is registered."));
    if (count == 0U) {
        GtkWidget *panel = kn_panel();
        gtk_box_append(GTK_BOX(panel),
                       kn_label("No games are registered yet. The game registry is ready for future modules.", NULL, true));
        gtk_box_append(GTK_BOX(content), panel);
    }
    for (i = 0U; i < count && i < KN_MAX_GAMES; i++) {
        GtkWidget *panel = kn_panel();
        gtk_box_append(GTK_BOX(panel), kn_label(list[i].name, "sectionTitle", true));
        if (list[i].description[0] != '\0') {
            gtk_box_append(GTK_BOX(panel), kn_label(list[i].description, NULL, true));
        }
        gtk_box_append(GTK_BOX(content), panel);
    }
    {
        GtkWidget *spacer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        gtk_widget_set_vexpand(spacer, TRUE);
        gtk_box_append(GTK_BOX(content), spacer);
    }
    return page;
}

/* ------------------------------------------------------------------------- */
/* Settings page                                                             */
/* ------------------------------------------------------------------------- */

typedef struct {
    KnUi *ui;
    GtkWidget *audio_check;
    GtkWidget *large_text_check;
    GtkWidget *learner_large_text_check;
    GtkWidget *reduce_motion_check;
    GtkWidget *music_entry;
    GtkWidget *notice_label;
    GtkWidget *import_entry;
    GtkWidget *import_notice_label;
} KnSettingsView;

static void kn_on_settings_save(GtkButton *b, gpointer user_data) {
    KnSettingsView *sv = (KnSettingsView *)user_data;
    KnUi *ui = sv->ui;
    KnSettings next = ui->app->settings;
    KnError err;
    char msg[512];
    (void)b;

    next.audio_enabled = gtk_check_button_get_active(GTK_CHECK_BUTTON(sv->audio_check));
    next.large_text = gtk_check_button_get_active(GTK_CHECK_BUTTON(sv->large_text_check));
    next.reduce_motion = gtk_check_button_get_active(GTK_CHECK_BUTTON(sv->reduce_motion_check));
    (void)kn_snprintf(next.music_file, sizeof(next.music_file), "%s",
                      gtk_editable_get_text(GTK_EDITABLE(sv->music_entry)));

    kn_error_clear(&err);
    if (!kn_settings_save(ui->app->paths.settings_path, &next, &err)) {
        (void)kn_snprintf(msg, sizeof(msg), "Could not save preferences: %s", err.message);
        gtk_label_set_text(GTK_LABEL(sv->notice_label), msg);
        return;
    }
    if (ui->has_active_profile) {
        bool learner_large = gtk_check_button_get_active(GTK_CHECK_BUTTON(sv->learner_large_text_check));
        if (!kn_settings_profile_set_bool(&ui->app->db, ui->active_profile.id, "large_text", learner_large, &err)) {
            (void)kn_snprintf(msg, sizeof(msg), "Could not save preferences: %s", err.message);
            gtk_label_set_text(GTK_LABEL(sv->notice_label), msg);
            return;
        }
    }

    ui->app->settings = next;
    kn_ui_apply_text_size(ui, ui->has_active_profile
                          ? (gtk_check_button_get_active(GTK_CHECK_BUTTON(sv->learner_large_text_check)) ? 1 : 0)
                          : -1);
    gtk_label_set_text(GTK_LABEL(sv->notice_label), "Preferences saved.");
}

static void kn_on_music_play(GtkButton *b, gpointer user_data) {
    KnSettingsView *sv = (KnSettingsView *)user_data;
    KnUi *ui = sv->ui;
    KnError err;
    const char *path = gtk_editable_get_text(GTK_EDITABLE(sv->music_entry));
    (void)b;
    kn_error_clear(&err);
    if (!ui->app->settings.audio_enabled) {
        gtk_label_set_text(GTK_LABEL(sv->notice_label),
                           "Enable local music and sound effects, then save preferences to play audio.");
        return;
    }
    if (kn_audio_play(path, true, &err)) {
        gtk_label_set_text(GTK_LABEL(sv->notice_label), "Playing local music…");
    } else {
        char msg[512];
        gtk_label_set_text(GTK_LABEL(sv->notice_label), err.message);
        (void)kn_snprintf(msg, sizeof(msg), "Audio playback error: %s", err.message);
        gtk_label_set_text(GTK_LABEL(ui->status_indicator), msg);
    }
}

static void kn_on_music_stop(GtkButton *b, gpointer user_data) {
    KnSettingsView *sv = (KnSettingsView *)user_data;
    (void)b;
    kn_audio_stop();
    gtk_label_set_text(GTK_LABEL(sv->notice_label), "Music stopped.");
}

typedef struct {
    KnSettingsView *sv;
    GtkWidget *anchor;
} KnMusicChooseCtx;

static void kn_on_music_chosen(GObject *source, GAsyncResult *res, gpointer user_data) {
    GtkFileDialog *dlg = GTK_FILE_DIALOG(source);
    KnMusicChooseCtx *mc = (KnMusicChooseCtx *)user_data;
    KnSettingsView *sv = mc->sv;
    GError *gerr = NULL;
    GFile *file = gtk_file_dialog_open_finish(dlg, res, &gerr);
    if (gerr != NULL) {
        g_error_free(gerr);
        g_object_unref(mc->anchor);
        g_free(mc);
        return;
    }
    if (file != NULL) {
        char *path = g_file_get_path(file);
        if (path != NULL) {
            KnError err;
            gtk_editable_set_text(GTK_EDITABLE(sv->music_entry), path);
            (void)kn_snprintf(sv->ui->app->settings.music_file, sizeof(sv->ui->app->settings.music_file), "%s", path);
            kn_error_clear(&err);
            (void)kn_settings_save(sv->ui->app->paths.settings_path, &sv->ui->app->settings, &err);
            g_free(path);
        }
        g_object_unref(file);
    }
    g_object_unref(mc->anchor);
    g_free(mc);
}

static void kn_on_music_choose(GtkButton *b, gpointer user_data) {
    KnSettingsView *sv = (KnSettingsView *)user_data;
    GtkFileDialog *dlg = gtk_file_dialog_new();
    GtkFileFilter *audio_filter = gtk_file_filter_new();
    GtkFileFilter *all_filter = gtk_file_filter_new();
    GListStore *store = g_list_store_new(GTK_TYPE_FILE_FILTER);
    (void)b;

    gtk_file_dialog_set_title(dlg, "Choose local music");
    gtk_file_dialog_set_modal(dlg, TRUE);
    gtk_file_filter_set_name(audio_filter, "Audio files");
    gtk_file_filter_add_pattern(audio_filter, "*.wav");
    gtk_file_filter_add_pattern(audio_filter, "*.mp3");
    gtk_file_filter_add_pattern(audio_filter, "*.ogg");
    gtk_file_filter_add_pattern(audio_filter, "*.flac");
    gtk_file_filter_add_pattern(audio_filter, "*.m4a");
    gtk_file_filter_set_name(all_filter, "All files");
    gtk_file_filter_add_pattern(all_filter, "*");
    g_list_store_append(store, audio_filter);
    g_list_store_append(store, all_filter);
    gtk_file_dialog_set_filters(dlg, G_LIST_MODEL(store));
    g_object_unref(audio_filter);
    g_object_unref(all_filter);
    g_object_unref(store);

    {
        const char *current = gtk_editable_get_text(GTK_EDITABLE(sv->music_entry));
        if (current != NULL && current[0] != '\0') {
            GFile *f = g_file_new_for_path(current);
            gtk_file_dialog_set_initial_file(dlg, f);
            g_object_unref(f);
        }
    }
    {
        KnMusicChooseCtx *mc = (KnMusicChooseCtx *)g_new0(KnMusicChooseCtx, 1);
        mc->sv = sv;
        /* Keep music_entry (and sv, attached to music_entry's data) alive
         * for the duration of the asynchronous file dialog. */
        mc->anchor = g_object_ref(GTK_WIDGET(sv->music_entry));
        gtk_file_dialog_open(dlg, GTK_WINDOW(sv->ui->window), NULL, kn_on_music_chosen, mc);
    }
    g_object_unref(dlg);
}

static void kn_on_import_content(GtkButton *b, gpointer user_data) {
    KnSettingsView *sv = (KnSettingsView *)user_data;
    KnUi *ui = sv->ui;
    const char *url = gtk_editable_get_text(GTK_EDITABLE(sv->import_entry));
    KnError err;
    KnHttpResult result;
    char *body;
    KnTemplate tpl;
    char out_path[KN_MAX_PATH];
    char file_name[KN_MAX_ID + 8];
    size_t body_cap = 512U * 1024U;

    (void)b;
    kn_error_clear(&err);
    if (url == NULL || strncmp(url, "http://", 7) != 0) {
        gtk_label_set_text(GTK_LABEL(sv->import_notice_label), "Enter an http:// URL to a lesson JSON file.");
        return;
    }
    body = (char *)malloc(body_cap);
    if (body == NULL) {
        gtk_label_set_text(GTK_LABEL(sv->import_notice_label), "Out of memory fetching URL.");
        return;
    }
    if (!kn_net_http_get(url, body, body_cap, &result, &err)) {
        gtk_label_set_text(GTK_LABEL(sv->import_notice_label), err.message);
        free(body);
        return;
    }
    if (!kn_content_parse_json(body, NULL, &tpl, &err)) {
        gtk_label_set_text(GTK_LABEL(sv->import_notice_label), err.message);
        free(body);
        return;
    }
    if (kn_snprintf(file_name, sizeof(file_name), "%s.json", tpl.template_id) < 0 ||
        !kn_path_join(out_path, sizeof(out_path), ui->app->paths.content_dir, file_name)) {
        kn_content_template_free(&tpl);
        gtk_label_set_text(GTK_LABEL(sv->import_notice_label), "Content path is too long.");
        free(body);
        return;
    }
    kn_content_template_free(&tpl);
    if (!kn_file_write_atomic(out_path, body, &err)) {
        gtk_label_set_text(GTK_LABEL(sv->import_notice_label), err.message);
        free(body);
        return;
    }
    free(body);

    if (!kn_content_load_dir(ui->app->paths.content_dir, &ui->app->content, &err)) {
        gtk_label_set_text(GTK_LABEL(sv->import_notice_label), err.message);
        return;
    }
    gtk_label_set_text(GTK_LABEL(sv->import_notice_label), "Content imported and loaded. Check the Lessons page.");
}

static GtkWidget *kn_ui_build_settings(KnUi *ui) {
    GtkWidget *content;
    GtkWidget *page = kn_page_base(&content);
    GtkWidget *options;
    GtkWidget *music_row;
    GtkWidget *music_buttons;
    GtkWidget *choose_btn;
    GtkWidget *play_btn;
    GtkWidget *stop_btn;
    GtkWidget *save_btn;
    GtkWidget *import_panel;
    GtkWidget *import_row;
    GtkWidget *import_btn;
    KnSettingsView *sv;
    bool learner_large = ui->app->settings.large_text;

    sv = (KnSettingsView *)calloc(1U, sizeof(*sv));
    if (sv == NULL) return page;
    sv->ui = ui;

    gtk_box_append(GTK_BOX(content),
                   kn_heading("Settings", "Preferences are stored locally on this device."));

    options = kn_panel();
    sv->audio_check = gtk_check_button_new_with_label("Enable local audio");
    sv->large_text_check = gtk_check_button_new_with_label("Use larger text");
    sv->learner_large_text_check = gtk_check_button_new_with_label("Use larger text for this learner");
    sv->reduce_motion_check = gtk_check_button_new_with_label("Reduce motion");

    if (ui->has_active_profile) {
        KnError err;
        kn_settings_profile_get_bool(&ui->app->db, ui->active_profile.id, "large_text",
                                     ui->app->settings.large_text, &learner_large, &err);
    }

    gtk_check_button_set_active(GTK_CHECK_BUTTON(sv->audio_check), ui->app->settings.audio_enabled);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(sv->large_text_check), ui->app->settings.large_text);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(sv->learner_large_text_check), learner_large);
    if (!ui->has_active_profile) {
        gtk_widget_set_sensitive(sv->learner_large_text_check, FALSE);
    }
    gtk_check_button_set_active(GTK_CHECK_BUTTON(sv->reduce_motion_check), ui->app->settings.reduce_motion);

    gtk_box_append(GTK_BOX(options), sv->audio_check);
    gtk_box_append(GTK_BOX(options), sv->large_text_check);
    gtk_box_append(GTK_BOX(options), sv->learner_large_text_check);
    gtk_box_append(GTK_BOX(options), sv->reduce_motion_check);
    gtk_box_append(GTK_BOX(options), kn_label("Optional local music (not bundled)", NULL, true));

    music_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    sv->music_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(sv->music_entry), "Choose a local audio file");
    gtk_editable_set_text(GTK_EDITABLE(sv->music_entry), ui->app->settings.music_file);
    gtk_widget_set_hexpand(sv->music_entry, TRUE);
    choose_btn = kn_button("Choose music file", false);
    play_btn = kn_button("Play", false);
    stop_btn = kn_button("Stop", false);

    music_buttons = music_row;
    gtk_box_append(GTK_BOX(music_buttons), sv->music_entry);
    gtk_box_append(GTK_BOX(music_buttons), choose_btn);
    gtk_box_append(GTK_BOX(music_buttons), play_btn);
    gtk_box_append(GTK_BOX(music_buttons), stop_btn);
    gtk_box_append(GTK_BOX(options), music_row);

    save_btn = kn_button("Save preferences", true);
    gtk_widget_set_halign(save_btn, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(options), save_btn);

    sv->notice_label = kn_label("", "muted", true);
    gtk_box_append(GTK_BOX(options), sv->notice_label);

    {
        GtkWidget *import_notice = kn_label("", "muted", true);
        import_panel = kn_panel();
        gtk_box_append(GTK_BOX(import_panel),
                       kn_label("Import lesson JSON over HTTP (http:// URL):", NULL, true));
        import_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        sv->import_entry = gtk_entry_new();
        gtk_entry_set_placeholder_text(GTK_ENTRY(sv->import_entry), "http://localhost:8000/lesson.json");
        gtk_widget_set_hexpand(sv->import_entry, TRUE);
        import_btn = kn_button("Import", false);
        gtk_box_append(GTK_BOX(import_row), sv->import_entry);
        gtk_box_append(GTK_BOX(import_row), import_btn);
        gtk_box_append(GTK_BOX(import_panel), import_row);
        gtk_box_append(GTK_BOX(import_panel), import_notice);
        sv->import_notice_label = import_notice;

        g_signal_connect(import_btn, "clicked", G_CALLBACK(kn_on_import_content), sv);
    }

    g_signal_connect(save_btn, "clicked", G_CALLBACK(kn_on_settings_save), sv);
    g_signal_connect(choose_btn, "clicked", G_CALLBACK(kn_on_music_choose), sv);
    g_signal_connect(play_btn, "clicked", G_CALLBACK(kn_on_music_play), sv);
    g_signal_connect(stop_btn, "clicked", G_CALLBACK(kn_on_music_stop), sv);
    g_object_set_data_full(G_OBJECT(sv->music_entry), "settings-view", sv, free);

    gtk_box_append(GTK_BOX(content), options);
    gtk_box_append(GTK_BOX(content), import_panel);
    gtk_box_append(GTK_BOX(content), kn_heading("About KidNet", "Native GTK 4 widgets • Offline-first • Local SQLite data"));

    {
        GtkWidget *spacer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        gtk_widget_set_vexpand(spacer, TRUE);
        gtk_box_append(GTK_BOX(content), spacer);
    }
    return page;
}

/* ------------------------------------------------------------------------- */
/* Keyboard handling: Escape/Back navigation and directional button focus    */
/* ------------------------------------------------------------------------- */

static bool kn_is_button_widget(GtkWidget *w) {
    return GTK_IS_BUTTON(w) || GTK_IS_TOGGLE_BUTTON(w) || GTK_IS_CHECK_BUTTON(w);
}

static void kn_collect_focusable_buttons(GtkWidget *root, GtkWindow *win, GPtrArray *out) {
    GtkWidget *child;
    if (root == NULL) return;
    if (GTK_IS_WIDGET(root)) {
        bool eff_visible = gtk_widget_get_visible(root);
        GtkWidget *p = gtk_widget_get_parent(root);
        while (eff_visible && p != NULL && p != GTK_WIDGET(win)) {
            if (!gtk_widget_get_visible(p)) eff_visible = false;
            p = gtk_widget_get_parent(p);
        }
        if (eff_visible && kn_is_button_widget(root) && gtk_widget_get_sensitive(root) && gtk_widget_get_focusable(root)) {
            g_ptr_array_add(out, root);
        }
        for (child = gtk_widget_get_first_child(root); child != NULL; child = gtk_widget_get_next_sibling(child)) {
            kn_collect_focusable_buttons(child, win, out);
        }
    }
}

static bool kn_move_button_focus(KnUi *ui, int dx, int dy) {
    GtkWidget *focus = gtk_root_get_focus(GTK_ROOT(ui->window));
    GtkWidget *current = focus;
    GPtrArray *candidates;
    graphene_point_t origin = { 0.0f, 0.0f };
    graphene_point_t center_local;
    double best_score = 0.0;
    GtkWidget *best = NULL;
    guint i;

    while (current != NULL && !kn_is_button_widget(current)) {
        current = gtk_widget_get_parent(current);
    }
    if (current == NULL || !kn_is_button_widget(current)) return false;

    center_local.x = (float)gtk_widget_get_width(current) / 2.0f;
    center_local.y = (float)gtk_widget_get_height(current) / 2.0f;
    if (!gtk_widget_compute_point(current, ui->window, &center_local, &origin)) {
        return false;
    }

    candidates = g_ptr_array_new();
    kn_collect_focusable_buttons(ui->window, GTK_WINDOW(ui->window), candidates);
    for (i = 0U; i < candidates->len; i++) {
        GtkWidget *cand = (GtkWidget *)g_ptr_array_index(candidates, i);
        graphene_point_t in = { 0.0f, 0.0f };
        graphene_point_t out;
        double ox, oy, primary, cross, score;
        if (cand == current) continue;
        in.x = (float)gtk_widget_get_width(cand) / 2.0f;
        in.y = (float)gtk_widget_get_height(cand) / 2.0f;
        if (!gtk_widget_compute_point(cand, ui->window, &in, &out)) continue;
        ox = (double)(out.x - origin.x);
        oy = (double)(out.y - origin.y);
        primary = ox * (double)dx + oy * (double)dy;
        if (primary <= 0.0) continue;
        cross = ox * (double)dy - oy * (double)dx;
        if (cross < 0.0) cross = -cross;
        score = primary + cross * 2.5;
        if (best == NULL || score < best_score) {
            best_score = score;
            best = cand;
        }
    }
    g_ptr_array_free(candidates, TRUE);
    if (best != NULL) {
        gtk_widget_grab_focus(best);
        return true;
    }
    return false;
}

static gboolean kn_on_window_key_pressed(GtkEventControllerKey *controller, guint keyval,
                                         guint keycode, GdkModifierType state, gpointer user_data) {
    KnUi *ui = (KnUi *)user_data;
    (void)controller;
    (void)keycode;
    (void)state;

    if (keyval == GDK_KEY_Escape || keyval == GDK_KEY_Back) {
        if (ui->showing_quiz) {
            kn_ui_navigate(ui, "lessons");
            return TRUE;
        }
        if (strcmp(ui->current_route, "home") != 0) {
            kn_ui_navigate(ui, "home");
            return TRUE;
        }
        return FALSE;
    }
    if (keyval == GDK_KEY_Left) return kn_move_button_focus(ui, -1, 0) ? TRUE : FALSE;
    if (keyval == GDK_KEY_Right) return kn_move_button_focus(ui, 1, 0) ? TRUE : FALSE;
    if (keyval == GDK_KEY_Up) return kn_move_button_focus(ui, 0, -1) ? TRUE : FALSE;
    if (keyval == GDK_KEY_Down) return kn_move_button_focus(ui, 0, 1) ? TRUE : FALSE;
    return FALSE;
}

/* ------------------------------------------------------------------------- */
/* Styling                                                                   */
/* ------------------------------------------------------------------------- */

static const char *KN_CSS_BASE =
    "window {\n"
    "  font-family: 'Arial', 'Liberation Sans', sans-serif;\n"
    "  font-size: 14pt;\n"
    "}\n"
    "window.large-text { font-size: 18pt; }\n"
    "#rootSurface {\n"
    "  background-image: linear-gradient(to bottom, #b8f5fb, #6ad8eb 55%, #47b8da);\n"
    "  color: #292047;\n"
    "}\n"
    "#sidebar {\n"
    "  background-image: linear-gradient(to bottom, #7138bd, #3d267f);\n"
    "  border-right: 5px solid #ff8a24;\n"
    "}\n"
    "label { color: #292047; }\n"
    "#brand { font-size: 29px; font-weight: 900; color: #fff3a5; }\n"
    "#subtitle { color: #d7faff; font-size: 13px; font-weight: 800; }\n"
    ".muted, #muted { color: #554876; }\n"
    "#pageTitle { color: #53308e; font-family: 'Trebuchet MS', 'Arial', sans-serif; font-size: 30px; font-weight: 900; }\n"
    "#sectionTitle { color: #482b80; font-size: 21px; font-weight: 850; }\n"
    "#bannerTitle { color: #fff8dc; font-size: 28px; font-weight: 900; }\n"
    "#bannerMuted { color: #fff8dc; font-size: 16px; font-weight: 700; }\n"
    "#errorText { color: #ff9a9a; font-weight: 700; }\n"
    "button {\n"
    "  color: #38245e;\n"
    "  background-color: #ffe66c;\n"
    "  background-image: linear-gradient(to bottom, #fff8ae, #ffe66c 45%, #ffc145);\n"
    "  border: 3px solid #67449b;\n"
    "  border-radius: 19px;\n"
    "  padding: 11px 16px;\n"
    "  min-height: 42px;\n"
    "  font-size: 16px;\n"
    "  font-weight: 800;\n"
    "}\n"
    "button:hover {\n"
    "  background-color: #a8f3b0;\n"
    "  background-image: linear-gradient(to bottom right, #d9ff90, #66e4d7);\n"
    "  border-color: #3a8b86;\n"
    "}\n"
    "button:focus { background-color: #fff3a5; background-image: none; border: 4px solid #ff6d28; }\n"
    "button:checked { background-color: #cbff73; background-image: none; border: 3px solid #ff762e; }\n"
    "button:active { background-color: #ffad43; background-image: none; }\n"
    "button:disabled { color: #81799a; background-color: #e6e3ed; background-image: none; }\n"
    "button#navButton {\n"
    "  background-color: rgba(255, 255, 255, 0.08);\n"
    "  background-image: none;\n"
    "  color: #fff8dc;\n"
    "  border: 2px solid rgba(255, 255, 255, 0.22);\n"
    "  border-radius: 15px;\n"
    "  padding: 8px 13px;\n"
    "  min-height: 45px;\n"
    "}\n"
    "button#navButton:checked, button#navButton:focus {\n"
    "  background-color: #ff8a24;\n"
    "  background-image: none;\n"
    "  color: #351961;\n"
    "  border: 3px solid #fff4aa;\n"
    "}\n"
    "button#primary {\n"
    "  color: #fffdf2;\n"
    "  background-color: #ff8c35;\n"
    "  background-image: linear-gradient(to bottom, #ff8c35, #f45537);\n"
    "  border-color: #763b91;\n"
    "}\n"
    "button#homeTile { font-size: 16px; }\n"
    "togglebutton#choiceButton {\n"
    "  background-color: #fffef1;\n"
    "  background-image: none;\n"
    "  border-radius: 14px;\n"
    "}\n"
    "togglebutton#choiceButton:checked { background-color: #cbff73; border-color: #ff762e; }\n"
    "#panel {\n"
    "  background-color: #fff8d6;\n"
    "  background-image: linear-gradient(to bottom, #fffde5, #fff2bd);\n"
    "  border: 3px solid #65459a;\n"
    "  border-radius: 21px;\n"
    "}\n"
    "#homeArt, #homeArtFallback {\n"
    "  min-height: 165px;\n"
    "  border: 5px solid #fff2a1;\n"
    "  border-radius: 24px;\n"
    "}\n"
    "#homeArt { background-color: #64d5ed; }\n"
    "#homeArtFallback { background-color: #173b62; }\n"
    "scrolledwindow { background: transparent; border: none; }\n"
    "list, entry, spinbutton, dropdown > button {\n"
    "  color: #292047;\n"
    "  background-color: #fffef1;\n"
    "  border: 3px solid #7251a2;\n"
    "  border-radius: 12px;\n"
    "  padding: 8px;\n"
    "}\n"
    "row { padding: 10px; }\n"
    "row:selected { background-color: #cfff75; color: #38245e; }\n"
    "checkbutton { color: #38245e; font-weight: 700; }\n"
    "checkbutton check { background-color: #fffef1; border: 2px solid #67449b; border-radius: 5px; min-width: 21px; min-height: 21px; }\n"
    "checkbutton check:checked { background-color: #a9ed51; border-color: #4a8d45; }\n"
    ".large-text #pageTitle { font-size: 36px; }\n"
    ".large-text #sectionTitle { font-size: 25px; }\n"
    ".large-text button { font-size: 19px; }\n"
    ".reduce-motion * { transition-property: none; transition-duration: 0s; }\n";

/* ------------------------------------------------------------------------- */
/* Shell and application lifecycle                                           */
/* ------------------------------------------------------------------------- */

static gboolean kn_on_window_close_request(GtkWindow *window, gpointer user_data) {
    KnUi *ui = (KnUi *)user_data;
    (void)window;
    kn_audio_stop();
    kn_game_manager_shutdown(&ui->game_manager);
    return FALSE;
}

static void kn_ui_build_shell(KnUi *ui) {
    GtkWidget *content_col;
    GtkWidget *header;
    GtkWidget *spacer;
    size_t i;

    ui->root_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_name(ui->root_box, "rootSurface");

    ui->sidebar = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_name(ui->sidebar, "sidebar");
    gtk_widget_set_size_request(ui->sidebar, 238, -1);
    gtk_widget_set_margin_top(ui->sidebar, 28);
    gtk_widget_set_margin_bottom(ui->sidebar, 20);
    gtk_widget_set_margin_start(ui->sidebar, 20);
    gtk_widget_set_margin_end(ui->sidebar, 16);

    gtk_box_append(GTK_BOX(ui->sidebar), kn_label("KidNet", "brand", false));
    gtk_box_append(GTK_BOX(ui->sidebar), kn_label("LEARN • PLAY • GROW", "subtitle", false));
    {
        GtkWidget *gap = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        gtk_widget_set_size_request(gap, -1, 8);
        gtk_box_append(GTK_BOX(ui->sidebar), gap);
    }

    for (i = 0U; i < KN_NAV_COUNT; i++) {
        GtkWidget *b = gtk_toggle_button_new_with_label(KN_NAV_ITEMS[i].label);
        gtk_widget_set_name(b, "navButton");
        gtk_widget_set_hexpand(b, TRUE);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(b), i == 0U);
        g_signal_connect(b, "clicked", G_CALLBACK(kn_ui_on_nav_clicked), ui);
        ui->nav_buttons[i] = b;
        gtk_box_append(GTK_BOX(ui->sidebar), b);
    }
    spacer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_vexpand(spacer, TRUE);
    gtk_box_append(GTK_BOX(ui->sidebar), spacer);
    gtk_box_append(GTK_BOX(ui->sidebar), kn_label("A little learning world, right at home.", "subtitle", true));

    content_col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    gtk_widget_set_hexpand(content_col, TRUE);
    gtk_widget_set_vexpand(content_col, TRUE);
    gtk_widget_set_margin_top(content_col, 16);
    gtk_widget_set_margin_bottom(content_col, 16);
    gtk_widget_set_margin_start(content_col, 22);
    gtk_widget_set_margin_end(content_col, 22);

    header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    ui->profile_indicator = kn_label("Learner: not selected", "sectionTitle", false);
    ui->status_indicator = kn_label("Offline learning • This device", "muted", false);
    gtk_widget_set_hexpand(ui->status_indicator, TRUE);
    gtk_widget_set_halign(ui->status_indicator, GTK_ALIGN_END);
    gtk_label_set_xalign(GTK_LABEL(ui->status_indicator), 1.0f);
    gtk_box_append(GTK_BOX(header), ui->profile_indicator);
    gtk_box_append(GTK_BOX(header), ui->status_indicator);
    gtk_box_append(GTK_BOX(content_col), header);

    ui->page_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_vexpand(ui->page_box, TRUE);
    gtk_widget_set_hexpand(ui->page_box, TRUE);
    gtk_box_append(GTK_BOX(content_col), ui->page_box);

    ui->footer = kn_label("KidNet is ready.", "muted", true);
    gtk_box_append(GTK_BOX(content_col), ui->footer);

    gtk_box_append(GTK_BOX(ui->root_box), ui->sidebar);
    gtk_box_append(GTK_BOX(ui->root_box), content_col);
}

static void kn_ui_on_activate(GtkApplication *gtk_app, gpointer user_data) {
    KnUi *ui = (KnUi *)user_data;
    GtkCssProvider *css = gtk_css_provider_new();
    GdkDisplay *display = gdk_display_get_default();
    KnProfileList profiles;
    KnError err;
    size_t i;

    ui->gtk_app = gtk_app;
    kn_game_manager_init(&ui->game_manager, &ui->app->games);

    ui->window = gtk_application_window_new(gtk_app);
    gtk_window_set_title(GTK_WINDOW(ui->window), "KidNet");
    gtk_window_set_default_size(GTK_WINDOW(ui->window), 1180, 780);
    gtk_widget_set_size_request(ui->window, 820, 600);

    if (css != NULL) {
#if GTK_CHECK_VERSION(4, 12, 0)
        gtk_css_provider_load_from_string(css, KN_CSS_BASE);
#else
        gtk_css_provider_load_from_data(css, KN_CSS_BASE, -1);
#endif
        gtk_style_context_add_provider_for_display(display, GTK_STYLE_PROVIDER(css),
                                                   GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
        g_object_unref(css);
    }

    kn_ui_build_shell(ui);
    gtk_window_set_child(GTK_WINDOW(ui->window), ui->root_box);

    {
        GtkEventController *key_ctrl = gtk_event_controller_key_new();
        g_signal_connect(key_ctrl, "key-pressed", G_CALLBACK(kn_on_window_key_pressed), ui);
        gtk_widget_add_controller(ui->window, key_ctrl);
    }

    g_signal_connect(ui->window, "close-request", G_CALLBACK(kn_on_window_close_request), ui);

    /* Restore active profile from settings (or single profile fallback). */
    kn_error_clear(&err);
    kn_profile_list(&ui->app->db, &profiles, &err);
    kn_ui_set_active_profile(ui, NULL);
    for (i = 0U; i < profiles.count; i++) {
        if (ui->app->settings.active_profile_id[0] != '\0' &&
            strcmp(profiles.items[i].id, ui->app->settings.active_profile_id) == 0) {
            kn_ui_set_active_profile(ui, &profiles.items[i]);
            break;
        }
    }
    if (!ui->has_active_profile && profiles.count == 1U) {
        kn_ui_set_active_profile(ui, &profiles.items[0]);
        kn_ui_save_active_profile(ui);
    }

    kn_ui_apply_text_size(ui, -1);
    if (ui->app->settings.active_profile_id[0] == '\0' && ui->has_active_profile) {
        kn_ui_save_active_profile(ui);
    }

    if (profiles.count == 0U) {
        kn_ui_show_onboarding(ui);
    } else if (!ui->has_active_profile) {
        kn_ui_navigate(ui, "profiles");
    } else {
        kn_ui_navigate(ui, "home");
    }

    if (ui->app->windowed) {
        gtk_window_present(GTK_WINDOW(ui->window));
    } else {
        gtk_window_present(GTK_WINDOW(ui->window));
        gtk_window_fullscreen(GTK_WINDOW(ui->window));
    }
}

int kn_ui_run(int argc, char **argv, KnApp *app) {
    GtkApplication *gtk_app;
    KnUi ui;
    int status;

    memset(&ui, 0, sizeof(ui));
    ui.app = app;
    ui.current_route[0] = '\0';
    gtk_app = gtk_application_new("org.kidnet.app", G_APPLICATION_NON_UNIQUE);
    if (gtk_app == NULL) {
        return 1;
    }
    g_signal_connect(gtk_app, "activate", G_CALLBACK(kn_ui_on_activate), &ui);
    status = g_application_run(G_APPLICATION(gtk_app), argc, argv);
    kn_audio_stop();
    kn_game_manager_shutdown(&ui.game_manager);
    g_object_unref(gtk_app);
    return status;
}
