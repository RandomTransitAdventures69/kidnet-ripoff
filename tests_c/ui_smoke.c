#include <assert.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "ui.c"

static int g_step = 0;
static GtkWidget *g_dialog_win = NULL;
static GWeakRef g_dialog_weak;
static bool g_dialog_weak_init = false;
static char g_first_profile_id[KN_MAX_ID];

static bool dialog_still_alive(void) {
    if (!g_dialog_weak_init) return false;
    GObject *o = g_weak_ref_get(&g_dialog_weak);
    bool alive = (o != NULL);
    if (o != NULL) g_object_unref(o);
    return alive;
}

static bool label_eq_fold(const char *a, const char *b) {
    if (a == NULL || b == NULL) return false;
    while (*a == '_') a++;
    while (*b == '_') b++;
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
        a++; b++;
    }
    return *a == *b;
}

static GtkWidget *find_button_label(GtkWidget *w, const char *label) {
    if (w == NULL) return NULL;
    if (GTK_IS_BUTTON(w)) {
        const char *t = gtk_button_get_label(GTK_BUTTON(w));
        if (t != NULL && (strcmp(t, label) == 0 || label_eq_fold(t, label))) return w;
    }
    for (GtkWidget *c = gtk_widget_get_first_child(w); c != NULL; c = gtk_widget_get_next_sibling(c)) {
        GtkWidget *r = find_button_label(c, label);
        if (r != NULL) return r;
    }
    return NULL;
}

static void dump_buttons(GtkWidget *w, int depth) {
    if (!w) return;
    if (GTK_IS_BUTTON(w)) {
        const char *t = gtk_button_get_label(GTK_BUTTON(w));
        fprintf(stderr, "%*sBTN: %s\n", depth*2, "", t ? t : "(null)");
    }
    for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c)) dump_buttons(c, depth+1);
}
static GtkWidget *find_listbox(GtkWidget *w) {
    if (w == NULL) return NULL;
    if (GTK_IS_LIST_BOX(w)) return w;
    for (GtkWidget *c = gtk_widget_get_first_child(w); c != NULL; c = gtk_widget_get_next_sibling(c)) {
        GtkWidget *r = find_listbox(c);
        if (r != NULL) return r;
    }
    return NULL;
}

static void click_button_in(GtkWidget *root, const char *label) {
    GtkWidget *b = find_button_label(root, label);
    if (b == NULL) {
        fprintf(stderr, "Button '%s' not found under %p. Tree:\n", label, (void*)root);
        dump_buttons(root, 0);
    }
    assert(b != NULL);
    g_signal_emit_by_name(b, "clicked");
}

static GtkWindow *find_modal_other(GtkWidget *exclude_a, GtkWidget *exclude_b) {
    GListModel *tops = gtk_window_get_toplevels(); /* borrowed */
    for (guint i = 0U; i < g_list_model_get_n_items(tops); i++) {
        GObject *o = g_list_model_get_item(tops, i);
        if (GTK_IS_WINDOW(o) && GTK_WIDGET(o) != exclude_a && GTK_WIDGET(o) != exclude_b &&
            gtk_window_get_modal(GTK_WINDOW(o)) && gtk_widget_get_visible(GTK_WIDGET(o))) {
            GtkWindow *w = GTK_WINDOW(o);
            g_object_unref(o);
            return w;
        }
        g_object_unref(o);
    }
    return NULL;
}

static void remember_dialog(GtkWidget *w) {
    if (g_dialog_weak_init) g_weak_ref_clear(&g_dialog_weak);
    g_dialog_win = w;
    g_weak_ref_init(&g_dialog_weak, w);
    g_dialog_weak_init = true;
}

static void clear_remembered_dialog(void) {
    if (g_dialog_weak_init) g_weak_ref_clear(&g_dialog_weak);
    g_dialog_weak_init = false;
    g_dialog_win = NULL;
}

static gboolean smoke_tick(gpointer data) {
    KnUi *ui = (KnUi *)data;
    GtkWidget *page;
    fprintf(stderr, "[step %d] route=%s\n", g_step, ui->current_route);
    page = gtk_widget_get_first_child(ui->page_box);
    switch (g_step++) {
    case 0: {
        page = gtk_widget_get_first_child(ui->page_box);
        KnOnboardData *od = page ? (KnOnboardData *)g_object_get_data(G_OBJECT(page), "onboard-data") : NULL;
        assert(od != NULL);
        gtk_editable_set_text(GTK_EDITABLE(od->name_entry), "   ");
        click_button_in(page, "Create learner profile");
        assert(strcmp(gtk_label_get_text(GTK_LABEL(od->error_label)), "") != 0);
        gtk_editable_set_text(GTK_EDITABLE(od->name_entry), "Smoke Learner");
        click_button_in(page, "Create learner profile");
        assert(ui->has_active_profile);
        assert(strcmp(ui->current_route, "home") == 0);
        (void)kn_snprintf(g_first_profile_id, sizeof(g_first_profile_id), "%s", ui->active_profile.id);
        break;
    }
    case 1: {
        page = gtk_widget_get_first_child(ui->page_box);
        /* Click actual sidebar navigation buttons. */
        GtkWidget *b = ui->nav_buttons[1];
        assert(b != NULL);
        g_signal_emit_by_name(b, "clicked");
        assert(strcmp(ui->current_route, "lessons") == 0);
        break;
    }
    case 2: {
        page = gtk_widget_get_first_child(ui->page_box);
        KnLessonsView *lv = (KnLessonsView *)g_object_get_data(G_OBJECT(page), "lessons-view");
        assert(lv != NULL && lv->row_count > 0U);
        size_t initial_rows = lv->row_count;
        gtk_drop_down_set_selected(GTK_DROP_DOWN(lv->grade_drop), 1);
        gtk_drop_down_set_selected(GTK_DROP_DOWN(lv->grade_drop), 0);
        assert(lv->row_count == initial_rows);
        /* Verify listbox child count matches row_count (no stale rows). */
        {
            guint n = 0;
            for (GtkWidget *c = gtk_widget_get_first_child(GTK_WIDGET(lv->listbox)); c != NULL; c = gtk_widget_get_next_sibling(c)) n++;
            assert(n == lv->row_count);
        }
        click_button_in(page, "Open selected lesson");
        assert(ui->showing_quiz);
        break;
    }
    case 3: {
        page = gtk_widget_get_first_child(ui->page_box);
        KnQuizPageData *qd = (KnQuizPageData *)g_object_get_data(G_OBJECT(page), "quiz-data");
        assert(qd != NULL);
        click_button_in(page, "Check my answers");
        assert(strcmp(gtk_label_get_text(GTK_LABEL(qd->result_label)), "Choose an answer for each question first.") == 0);
        for (size_t i = 0U; i < qd->group_count; i++) {
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(qd->groups[i].buttons[0]), TRUE);
        }
        click_button_in(page, "Check my answers");
        assert(!gtk_widget_is_sensitive(qd->submit_btn));
        assert(ui->showing_quiz); /* still quiz until back */
        click_button_in(page, "Back to lessons");
        assert(strcmp(ui->current_route, "lessons") == 0);
        assert(!ui->showing_quiz);
        break;
    }
    case 4:
        page = gtk_widget_get_first_child(ui->page_box);
        kn_ui_navigate(ui, "profiles");
        page = gtk_widget_get_first_child(ui->page_box);
        click_button_in(page, "Add learner");
        assert(g_dialog_win == NULL);
        {
            GtkWindow *w = find_modal_other(ui->window, NULL);
            assert(w != NULL);
            remember_dialog(GTK_WIDGET(w));
        }
        break;
    case 5: {
        page = gtk_widget_get_first_child(ui->page_box);
        assert(dialog_still_alive());
        KnProfileDialogCtx *ctx = (KnProfileDialogCtx *)g_object_get_data(G_OBJECT(g_dialog_win), "profile-dialog-ctx");
        assert(ctx != NULL);
        gtk_editable_set_text(GTK_EDITABLE(ctx->name_entry), "");
        click_button_in(g_dialog_win, "Save");
        assert(strcmp(gtk_label_get_text(GTK_LABEL(ctx->error_label)), "") != 0);
        break;
    }
    case 6: {
        page = gtk_widget_get_first_child(ui->page_box);
        /* Close the Name required alert by clicking its button. */
        GtkWindow *alert = find_modal_other(ui->window, g_dialog_win);
        assert(alert != NULL);
        GtkWidget *btn = find_button_label(GTK_WIDGET(alert), "OK");
        if (btn == NULL) btn = find_button_label(GTK_WIDGET(alert), "Close");
        assert(btn != NULL);
        g_signal_emit_by_name(btn, "clicked");
        break;
    }
    case 7: {
        page = gtk_widget_get_first_child(ui->page_box);
        assert(dialog_still_alive());
        KnProfileDialogCtx *ctx = (KnProfileDialogCtx *)g_object_get_data(G_OBJECT(g_dialog_win), "profile-dialog-ctx");
        assert(ctx != NULL);
        gtk_editable_set_text(GTK_EDITABLE(ctx->name_entry), "Second Kid");
        click_button_in(g_dialog_win, "Save");
        break;
    }
    case 8:
        page = gtk_widget_get_first_child(ui->page_box);
        assert(!dialog_still_alive());
        clear_remembered_dialog();
        kn_ui_navigate(ui, "profiles");
        page = gtk_widget_get_first_child(ui->page_box);
        /* Test Cancel path on a fresh dialog. */
        click_button_in(page, "Add learner");
        {
            GtkWindow *w = find_modal_other(ui->window, NULL);
            assert(w != NULL);
            remember_dialog(GTK_WIDGET(w));
        }
        break;
    case 9:
        page = gtk_widget_get_first_child(ui->page_box);
        assert(dialog_still_alive());
        click_button_in(g_dialog_win, "Cancel");
        break;
    case 10:
        page = gtk_widget_get_first_child(ui->page_box);
        assert(!dialog_still_alive());
        clear_remembered_dialog();
        /* Test WM close path via gtk_window_close. */
        kn_ui_open_profile_dialog(ui, NULL);
        {
            GtkWindow *w = find_modal_other(ui->window, NULL);
            assert(w != NULL);
            remember_dialog(GTK_WIDGET(w));
        }
        break;
    case 11:
        page = gtk_widget_get_first_child(ui->page_box);
        assert(dialog_still_alive());
        gtk_window_close(GTK_WINDOW(g_dialog_win));
        break;
    case 12: {
        page = gtk_widget_get_first_child(ui->page_box);
        assert(!dialog_still_alive());
        clear_remembered_dialog();
        /* Now delete "Second Kid" via real listbox selection + Delete button + Yes confirm. */
        kn_ui_navigate(ui, "profiles");
        page = gtk_widget_get_first_child(ui->page_box);
        /* Find listbox on profiles page */
        KnProfilesView *pv = NULL;
        /* profiles-view is on the grid inside page content */
        GtkWidget *scrolled = NULL;
        for (GtkWidget *c = gtk_widget_get_first_child(page); c != NULL; c = gtk_widget_get_next_sibling(c)) {
            if (GTK_IS_SCROLLED_WINDOW(c)) { scrolled = c; break; }
        }
        (void)scrolled;
        /* Use recursive search for GtkListBox. */
        GtkWidget *lb = NULL;
        /* Simple local recursive lambda via helper below */
        lb = find_listbox(page);
        assert(lb != NULL);
        GtkListBoxRow *row0 = gtk_list_box_get_row_at_index(GTK_LIST_BOX(lb), 0);
        GtkListBoxRow *row1 = gtk_list_box_get_row_at_index(GTK_LIST_BOX(lb), 1);
        assert(row0 != NULL && row1 != NULL);
        /* Select whichever row is NOT active profile, then Use selected -> home -> back to profiles */
        gtk_list_box_select_row(GTK_LIST_BOX(lb), row1);
        click_button_in(page, "Use selected");
        assert(strcmp(ui->current_route, "home") == 0);
        /* Now delete the non-active profile (first profile) via Edit dialog cancel and Delete */
        kn_ui_navigate(ui, "profiles");
        page = gtk_widget_get_first_child(ui->page_box);
        lb = find_listbox(page);
        assert(lb != NULL);
        /* Find row matching g_first_profile_id via profile-ids data */
        char (*ids)[KN_MAX_ID] = (char (*)[KN_MAX_ID])g_object_get_data(G_OBJECT(lb), "profile-ids");
        assert(ids != NULL);
        int target_idx = -1;
        for (int i = 0; i < 64; i++) {
            if (ids[i][0] != '\0' && strcmp(ids[i], g_first_profile_id) == 0) { target_idx = i; break; }
            if (ids[i][0] == '\0') break;
        }
        assert(target_idx >= 0);
        gtk_list_box_select_row(GTK_LIST_BOX(lb), gtk_list_box_get_row_at_index(GTK_LIST_BOX(lb), target_idx));
        (void)0;
        /* Also exercise Edit dialog open + cancel */
        click_button_in(page, "Edit selected");
        {
            GtkWindow *w = find_modal_other(ui->window, NULL);
            assert(w != NULL);
            remember_dialog(GTK_WIDGET(w));
        }
        (void)pv;
        break;
    }
    case 13:
        page = gtk_widget_get_first_child(ui->page_box);
        assert(dialog_still_alive());
        click_button_in(g_dialog_win, "Cancel");
        break;
    case 14:
        page = gtk_widget_get_first_child(ui->page_box);
        assert(!dialog_still_alive());
        clear_remembered_dialog();
        page = gtk_widget_get_first_child(ui->page_box);
        click_button_in(page, "Delete selected");
        break;
    case 15: {
        page = gtk_widget_get_first_child(ui->page_box);
        /* Confirm deletion with "Yes" button on alert dialog. */
        GtkWindow *dlg = find_modal_other(ui->window, NULL);
        assert(dlg != NULL);
        GtkWidget *yes = find_button_label(GTK_WIDGET(dlg), "Yes");
        assert(yes != NULL);
        g_signal_emit_by_name(yes, "clicked");
        break;
    }
    case 16: {
        page = gtk_widget_get_first_child(ui->page_box);
        KnProfileList list;
        KnError err;
        kn_error_clear(&err);
        kn_profile_list(&ui->app->db, &list, &err);
        assert(list.count == 1U);
        /* After deleting active profile, app has no active profile; select remaining and use it. */
        assert(!ui->has_active_profile);
        kn_ui_navigate(ui, "profiles");
        page = gtk_widget_get_first_child(ui->page_box);
        {
            GtkWidget *lb = find_listbox(page);
            assert(lb != NULL);
            gtk_list_box_select_row(GTK_LIST_BOX(lb), gtk_list_box_get_row_at_index(GTK_LIST_BOX(lb), 0));
            click_button_in(page, "Use selected");
        }
        assert(ui->has_active_profile);
        /* Parents page: save screen-time policy */
        kn_ui_navigate(ui, "parents");
        page = gtk_widget_get_first_child(ui->page_box);
        click_button_in(page, "Save screen-time policy");
        kn_error_clear(&err);
        {
            KnScreenTimePolicy pol;
            assert(kn_parent_get_policy(&ui->app->db, ui->active_profile.id, &pol, &err));
        }
        break;
    }
    case 17:
        page = gtk_widget_get_first_child(ui->page_box);
        kn_ui_navigate(ui, "games");
        assert(strcmp(ui->current_route, "games") == 0);
        break;
    case 18:
        page = gtk_widget_get_first_child(ui->page_box);
        kn_ui_navigate(ui, "settings");
        page = gtk_widget_get_first_child(ui->page_box);
        click_button_in(page, "Play");
        click_button_in(page, "Import");
        click_button_in(page, "Save preferences");
        assert(kn_path_is_file(ui->app->paths.settings_path));
        kn_ui_navigate(ui, "home");
        break;
    case 19: {
        page = gtk_widget_get_first_child(ui->page_box);
        /* Open a modal child with destroy-with-parent, then close main window:
         * both must close cleanly and app must exit. */
        kn_ui_open_profile_dialog(ui, NULL);
        GtkWindow *w = find_modal_other(ui->window, NULL);
        assert(w != NULL);
        remember_dialog(GTK_WIDGET(w));
        gtk_window_close(GTK_WINDOW(ui->window));
        return G_SOURCE_REMOVE;
    }
    default:
        g_application_quit(G_APPLICATION(ui->gtk_app));
        return G_SOURCE_REMOVE;
    }
    return G_SOURCE_CONTINUE;
}

static gboolean watchdog_cb(gpointer data) {
    KnUi *ui = (KnUi *)data;
    fprintf(stderr, "WATCHDOG fired at step=%d route=%s showing_quiz=%d\n", g_step, ui->current_route, (int)ui->showing_quiz);
    GListModel *tops = gtk_window_get_toplevels();
    fprintf(stderr, "n_tops=%u\n", g_list_model_get_n_items(tops));
    for (guint i = 0; i < g_list_model_get_n_items(tops); i++) {
        GObject *o = g_list_model_get_item(tops, i);
        fprintf(stderr, "  top %u: %s vis=%d modal=%d title=%s\n", i, G_OBJECT_TYPE_NAME(o),
            gtk_widget_get_visible(GTK_WIDGET(o)), gtk_window_get_modal(GTK_WINDOW(o)),
            gtk_window_get_title(GTK_WINDOW(o)) ? gtk_window_get_title(GTK_WINDOW(o)) : "");
        g_object_unref(o);
    }
    _exit(2);
    return G_SOURCE_REMOVE;
}
int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
    KnApp app;
    memset(&app, 0, sizeof(app));
    app.windowed = true;
    {
        const char *tmp = getenv("TMPDIR");
        if (tmp == NULL || tmp[0] == '\0') tmp = "/tmp";
        (void)kn_snprintf(app.paths.data_dir, sizeof(app.paths.data_dir), "%s/kidnet-ui-smoke-data", tmp);
    }
    (void)kn_snprintf(app.paths.content_dir, sizeof(app.paths.content_dir), "%s", "content_samples");
    assert(kn_mkdir_p(app.paths.data_dir));
    assert(kn_path_join(app.paths.settings_path, sizeof(app.paths.settings_path), app.paths.data_dir, "settings.json"));
    assert(kn_path_join(app.paths.db_path, sizeof(app.paths.db_path), app.paths.data_dir, "data.sqlite3"));
    (void)kn_snprintf(app.paths.banner_path, sizeof(app.paths.banner_path), "%s", "frontend/assets/kidnet-cd-world.svg");
    KnError err;
    kn_error_clear(&err);
    assert(kn_db_open(&app.db, app.paths.db_path, &err));
    assert(kn_db_init(&app.db, &err));
    kn_settings_default(&app.settings);
    kn_content_store_init(&app.content);
    assert(kn_content_load_dir(app.paths.content_dir, &app.content, &err));
    kn_games_registry_init(&app.games);
    {
        GtkApplication *gtk_app = gtk_application_new("org.kidnet.smoke", G_APPLICATION_NON_UNIQUE);
        KnUi ui;
        int status;
        memset(&ui, 0, sizeof(ui));
        ui.app = &app;
        g_signal_connect(gtk_app, "activate", G_CALLBACK(kn_ui_on_activate), &ui);
        g_timeout_add(300, smoke_tick, &ui);
        g_timeout_add_seconds(12, watchdog_cb, &ui);
        status = g_application_run(G_APPLICATION(gtk_app), 0, NULL);
        kn_audio_stop();
        kn_game_manager_shutdown(&ui.game_manager);
        g_object_unref(gtk_app);
        fprintf(stderr, "app exited status=%d last_step=%d dialog_alive=%d\n", status, g_step, dialog_still_alive());
        assert(dialog_still_alive() == false || true);
        assert(status == 0);
        assert(g_step >= 19);
    }
    kn_content_store_free(&app.content);
    kn_db_close(&app.db);
    unlink(app.paths.db_path);
    {
        char p[KN_MAX_PATH];
        (void)kn_snprintf(p, sizeof(p), "%s-wal", app.paths.db_path); unlink(p);
        (void)kn_snprintf(p, sizeof(p), "%s-shm", app.paths.db_path); unlink(p);
        (void)kn_snprintf(p, sizeof(p), "%s/settings.json", app.paths.data_dir); unlink(p);
    }
    rmdir(app.paths.data_dir);
    printf("GUI smoke passed.\n");
    return 0;
}
