#include "ui_menu.h"
#include "features.h"
#include "highlight.h"

/* Popover dismiss helper */

static void popdown_menu_popover(GtkButton *button) {
    GtkWidget *popover =
        g_object_get_data(G_OBJECT(button), "menu-popover");
    if (popover != NULL)
        gtk_popover_popdown(GTK_POPOVER(popover));
}

/* Menu item callbacks */

static void on_menu_open_clicked(GtkButton *button, gpointer user_data) {
    popdown_menu_popover(button);
    run_or_defer_action(user_data, PENDING_ACTION_OPEN);
}

static void on_menu_save_clicked(GtkButton *button, gpointer user_data) {
    AppWidgets *app = user_data;
    popdown_menu_popover(button);
    if (app->current_file != NULL)
        save_buffer_to_file_path(app, app->current_file);
    else
        show_save_dialog(app, "Save File");
}

static void on_menu_save_as_clicked(GtkButton *button, gpointer user_data) {
    popdown_menu_popover(button);
    show_save_dialog(user_data, "Save File As");
}


static void on_menu_quit_clicked(GtkButton *button, gpointer user_data) {
    popdown_menu_popover(button);
    run_or_defer_action(user_data, PENDING_ACTION_QUIT);
}

static void on_menu_font_clicked(GtkButton *button, gpointer user_data) {
    popdown_menu_popover(button);
    show_font_dialog(user_data);
}

static void on_menu_zoom_in_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    apply_zoom(user_data, +1);
}

static void on_menu_zoom_out_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    apply_zoom(user_data, -1);
}

static void on_menu_goto_clicked(GtkButton *button, gpointer user_data) {
    popdown_menu_popover(button);
    goto_line_dialog(user_data);
}

/* Toggle callbacks */

static void on_word_wrap_toggled(GtkCheckButton *check, gpointer user_data) {
    toggle_word_wrap(user_data, gtk_check_button_get_active(check));
}

static void on_highlight_line_toggled(GtkCheckButton *check, gpointer user_data) {
    toggle_highlight_line(user_data, gtk_check_button_get_active(check));
}

static void on_dark_mode_toggled(GtkCheckButton *check, gpointer user_data) {
    toggle_dark_mode(user_data, gtk_check_button_get_active(check));
}

static void on_autocorrect_toggled(GtkCheckButton *check, gpointer user_data) {
    AppWidgets *app = user_data;
    app->autocorrect_enabled = gtk_check_button_get_active(check);
    set_status(app, app->autocorrect_enabled
               ? "Autocorrect on." : "Autocorrect off.");
}

static void on_read_only_toggled(GtkCheckButton *check, gpointer user_data) {
    toggle_read_only(user_data, gtk_check_button_get_active(check));
}

static void on_syntax_highlight_toggled(GtkCheckButton *check, gpointer user_data) {
    toggle_syntax_highlight(user_data, gtk_check_button_get_active(check));
}

static void on_auto_save_toggled(GtkCheckButton *check, gpointer user_data) {
    autosave_set_enabled(user_data, gtk_check_button_get_active(check));
}

static void on_load_more_chunk_changed(GtkSpinButton *spin, gpointer user_data) {
    set_lazy_load_lines_per_chunk(
        user_data,
        (gsize)gtk_spin_button_get_value_as_int(spin)
    );
}

/* Widget factories */

static GtkWidget *make_section_label(const gchar *text, GtkWidget *popover) {
    GtkWidget *lbl = gtk_label_new(text);
    gtk_widget_add_css_class(lbl, "menu-section-label");
    gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
    g_object_set_data(G_OBJECT(lbl), "menu-popover", popover);
    return lbl;
}

static GtkWidget *make_item_button(const gchar *label, GtkWidget *popover) {
    GtkWidget *btn = gtk_button_new_with_label(label);
    gtk_widget_add_css_class(btn, "flat");
    g_object_set_data(G_OBJECT(btn), "menu-popover", popover);
    return btn;
}

/* Two equal-width buttons in a horizontal row appended to parent_box */
static void append_row2(GtkWidget *parent_box, GtkWidget *a, GtkWidget *b) {
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_hexpand(a, TRUE);
    gtk_widget_set_hexpand(b, TRUE);
    gtk_box_append(GTK_BOX(row), a);
    gtk_box_append(GTK_BOX(row), b);
    gtk_box_append(GTK_BOX(parent_box), row);
}

/* build_hamburger_menu */

GtkWidget *build_hamburger_menu(AppWidgets *app) {
    /* ── Button ── */
    GtkWidget *menu_button = gtk_menu_button_new();
    gtk_widget_add_css_class(menu_button, "flat");
    gtk_widget_set_tooltip_text(menu_button, "More options");
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(menu_button),
                                   "open-menu-symbolic");

    /* ── Popover shell ── */
    GtkWidget *menu_popover = gtk_popover_new();
    gtk_popover_set_has_arrow(GTK_POPOVER(menu_popover), FALSE);

    /* ── Scrolled container (fixes macOS height-calculation bug) ── */
    GtkWidget *scroller = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroller),
                                    GTK_POLICY_NEVER,
                                    GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_height(
        GTK_SCROLLED_WINDOW(scroller), TRUE);
    gtk_scrolled_window_set_max_content_height(
        GTK_SCROLLED_WINDOW(scroller), 520);

    /* ── Menu content box ── */
    GtkWidget *menu_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_add_css_class(menu_box, "editor-menu");
    gtk_widget_set_size_request(menu_box, 260, -1);

    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller), menu_box);
    gtk_popover_set_child(GTK_POPOVER(menu_popover), scroller);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(menu_button), menu_popover);

    /* ── Quick access ── */
    GtkWidget *goto_btn = make_item_button("Go to Line…", menu_popover);
    GtkWidget *quit_btn = make_item_button("Quit",         menu_popover);
    append_row2(menu_box, goto_btn, quit_btn);
    gtk_box_append(GTK_BOX(menu_box),
                   gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));

    /* ── File ── */
    gtk_box_append(GTK_BOX(menu_box),
                   make_section_label("File", menu_popover));
    GtkWidget *open_btn    = make_item_button("Open",    menu_popover);
    GtkWidget *save_btn    = make_item_button("Save",    menu_popover);
    GtkWidget *save_as_btn = make_item_button("Save As", menu_popover);
    append_row2(menu_box, open_btn, save_btn);
    GtkWidget *save_as_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_hexpand(save_as_btn, TRUE);
    gtk_box_append(GTK_BOX(save_as_row), save_as_btn);
    gtk_box_append(GTK_BOX(menu_box), save_as_row);
    gtk_box_append(GTK_BOX(menu_box),
                   gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));

    /* ── View ── */
    gtk_box_append(GTK_BOX(menu_box),
                   make_section_label("View", menu_popover));
    GtkWidget *word_wrap_check = gtk_check_button_new_with_label("Word Wrap");
    GtkWidget *dark_mode_check = gtk_check_button_new_with_label("Dark Mode");
    GtkWidget *highlight_check = gtk_check_button_new_with_label("Highlight Line");
    GtkWidget *syntax_check    = gtk_check_button_new_with_label("Syntax Colors");
    append_row2(menu_box, word_wrap_check, dark_mode_check);
    append_row2(menu_box, highlight_check, syntax_check);
    gtk_box_append(GTK_BOX(menu_box),
                   gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));

    /* ── Font & Zoom ── */
    gtk_box_append(GTK_BOX(menu_box),
                   make_section_label("Font & Zoom", menu_popover));
    GtkWidget *font_btn     = make_item_button("Font…",    menu_popover);
    GtkWidget *zoom_in_btn  = make_item_button("Zoom In",  menu_popover);
    GtkWidget *zoom_out_btn = make_item_button("Zoom Out", menu_popover);
    append_row2(menu_box, font_btn, zoom_in_btn);
    GtkWidget *zoom_out_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_hexpand(zoom_out_btn, TRUE);
    gtk_box_append(GTK_BOX(zoom_out_row), zoom_out_btn);
    gtk_box_append(GTK_BOX(menu_box), zoom_out_row);
    gtk_box_append(GTK_BOX(menu_box),
                   gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));

    /* ── Editing ── */
    gtk_box_append(GTK_BOX(menu_box),
                   make_section_label("Editing", menu_popover));
    GtkWidget *autocorrect_check = gtk_check_button_new_with_label("Autocorrect");
    GtkWidget *read_only_check   = gtk_check_button_new_with_label("Read Only");
    GtkWidget *auto_save_check   = gtk_check_button_new_with_label("Auto-save");
    append_row2(menu_box, autocorrect_check, read_only_check);
    GtkWidget *auto_save_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_hexpand(auto_save_check, TRUE);
    gtk_box_append(GTK_BOX(auto_save_row), auto_save_check);
    gtk_box_append(GTK_BOX(menu_box), auto_save_row);
    gtk_box_append(GTK_BOX(menu_box),
                   gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));

    /* ── Loading ── */
    gtk_box_append(GTK_BOX(menu_box),
                   make_section_label("Loading", menu_popover));
    GtkWidget *load_more_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *load_more_label = gtk_label_new("Lines per click");
    GtkAdjustment *load_more_adjustment = gtk_adjustment_new(
        (gdouble)app->lazy_load_lines_per_chunk,
        (gdouble)MIN_LAZY_LOAD_LINES_PER_CHUNK,
        (gdouble)MAX_LAZY_LOAD_LINES_PER_CHUNK,
        50.0,
        250.0,
        0.0
    );
    GtkWidget *load_more_spin =
        gtk_spin_button_new(load_more_adjustment, 1.0, 0);
    GtkWidget *load_more_eta_label =
        gtk_label_new("Open a large file to estimate the next load time.");
    gtk_widget_add_css_class(load_more_row, "menu-inline-row");
    gtk_label_set_xalign(GTK_LABEL(load_more_label), 0.0f);
    gtk_widget_set_hexpand(load_more_label, TRUE);
    gtk_spin_button_set_numeric(GTK_SPIN_BUTTON(load_more_spin), TRUE);
    gtk_widget_set_tooltip_text(
        load_more_spin,
        "Choose how many lines the Load More button should read at once."
    );
    gtk_box_append(GTK_BOX(load_more_row), load_more_label);
    gtk_box_append(GTK_BOX(load_more_row), load_more_spin);
    gtk_box_append(GTK_BOX(menu_box), load_more_row);
    gtk_widget_add_css_class(load_more_eta_label, "menu-hint-label");
    gtk_label_set_xalign(GTK_LABEL(load_more_eta_label), 0.0f);
    gtk_label_set_wrap(GTK_LABEL(load_more_eta_label), TRUE);
    gtk_box_append(GTK_BOX(menu_box), load_more_eta_label);
    gtk_box_append(GTK_BOX(menu_box),
                   gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));

    /* ── Recent Files ── */
    gtk_box_append(GTK_BOX(menu_box),
                   make_section_label("Recent Files", menu_popover));
    GtkWidget *recent_files_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_box_append(GTK_BOX(menu_box), recent_files_box);

    /* ── Store recent_files_box on app ── */
    app->recent_files_box = recent_files_box;
    app->load_more_eta_label = GTK_LABEL(load_more_eta_label);

    /* ── Default checkbox states ── */
    gtk_check_button_set_active(GTK_CHECK_BUTTON(autocorrect_check), TRUE);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(word_wrap_check),   FALSE);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(highlight_check),   FALSE);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(syntax_check),      TRUE);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(dark_mode_check),   FALSE);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(read_only_check),   FALSE);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(auto_save_check),   TRUE);

    /* ── Connect all signals ── */
    g_signal_connect(open_btn,         "clicked", G_CALLBACK(on_menu_open_clicked),      app);
    g_signal_connect(save_btn,         "clicked", G_CALLBACK(on_menu_save_clicked),      app);
    g_signal_connect(save_as_btn,      "clicked", G_CALLBACK(on_menu_save_as_clicked),   app);
    g_signal_connect(font_btn,         "clicked", G_CALLBACK(on_menu_font_clicked),      app);
    g_signal_connect(zoom_in_btn,      "clicked", G_CALLBACK(on_menu_zoom_in_clicked),   app);
    g_signal_connect(zoom_out_btn,     "clicked", G_CALLBACK(on_menu_zoom_out_clicked),  app);
    g_signal_connect(goto_btn,          "clicked", G_CALLBACK(on_menu_goto_clicked),           app);
    g_signal_connect(quit_btn,          "clicked", G_CALLBACK(on_menu_quit_clicked),           app);

    g_signal_connect(word_wrap_check,    "toggled", G_CALLBACK(on_word_wrap_toggled),        app);
    g_signal_connect(dark_mode_check,    "toggled", G_CALLBACK(on_dark_mode_toggled),        app);
    g_signal_connect(highlight_check,    "toggled", G_CALLBACK(on_highlight_line_toggled),   app);
    g_signal_connect(syntax_check,       "toggled", G_CALLBACK(on_syntax_highlight_toggled), app);
    g_signal_connect(autocorrect_check,  "toggled", G_CALLBACK(on_autocorrect_toggled),      app);
    g_signal_connect(read_only_check,    "toggled", G_CALLBACK(on_read_only_toggled),        app);
    g_signal_connect(auto_save_check,    "toggled", G_CALLBACK(on_auto_save_toggled),        app);
    g_signal_connect(load_more_spin,     "value-changed", G_CALLBACK(on_load_more_chunk_changed), app);

    return menu_button;
}
