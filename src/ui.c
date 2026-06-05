#include "app.h"
#include "autocorrect.h"
#include "features.h"
#include "highlight.h"
#include "history.h"
#include "piece_table.h"
#include "ui_callbacks.h"
#include "ui_menu.h"

#include <pango/pangocairo.h>

/* ---- Application CSS ----------------------------------------------------- */

static void load_editor_css(GdkDisplay *display) {
    GtkCssProvider *provider = gtk_css_provider_new();
    const gchar *css =
        ".editor-status {"
        "  padding: 4px 8px;"
        "  border-top: 1px solid alpha(currentColor, 0.15);"
        "  background: alpha(currentColor, 0.03);"
        "}"
        ".editor-menu button {"
        "  font-size: 0.9em;"
        "  padding-top: 3px;"
        "  padding-bottom: 3px;"
        "}"
        ".editor-menu .menu-section-label {"
        "  font-size: 0.8em;"
        "  font-weight: bold;"
        "  padding: 6px 8px 2px 8px;"
        "  opacity: 0.6;"
        "}"
        ".find-bar-inner {"
        "  padding: 4px 8px;"
        "  border-top: 1px solid alpha(currentColor, 0.15);"
        "}"
        ".find-bar-inner label {"
        "  margin-right: 4px;"
        "}"
        ".find-bar-inner entry {"
        "  min-width: 160px;"
        "  margin-right: 8px;"
        "}"
        "scrollbar {"
        "  min-width: 14px;"
        "  min-height: 14px;"
        "}"
        "scrollbar.vertical slider {"
        "  min-width: 14px;"
        "  min-height: 30px;"
        "  border-radius: 7px;"
        "  margin: 2px;"
        "}"
        "scrollbar.horizontal slider {"
        "  min-height: 14px;"
        "  min-width: 30px;"
        "  border-radius: 7px;"
        "  margin: 2px;"
        "}";

    gtk_css_provider_load_from_string(provider, css);
    gtk_style_context_add_provider_for_display(
        display, GTK_STYLE_PROVIDER(provider),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(provider);
}

/* ---- Main window --------------------------------------------------------- */

void activate(GtkApplication *application, gpointer user_data) {
    (void)user_data;

    /* ── Window & title bar ── */
    GtkWidget *window    = gtk_application_window_new(application);
    GtkWidget *file_label = gtk_label_new("Untitled");
    GtkWidget *title_bar  = gtk_header_bar_new();
    gtk_window_set_default_size(GTK_WINDOW(window), 960, 640);
    gtk_label_set_ellipsize(GTK_LABEL(file_label), PANGO_ELLIPSIZE_END);
    gtk_widget_set_hexpand(file_label, TRUE);
    gtk_header_bar_set_title_widget(GTK_HEADER_BAR(title_bar), file_label);
    gtk_header_bar_set_show_title_buttons(GTK_HEADER_BAR(title_bar), TRUE);
    gtk_window_set_titlebar(GTK_WINDOW(window), title_bar);

    load_editor_css(gtk_widget_get_display(window));

    /* ── Root layout ── */
    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

    /* ── Toolbar buttons (non-menu) ── */
    GtkWidget *new_button       = gtk_button_new_from_icon_name("document-new-symbolic");
    GtkWidget *undo_button      = gtk_button_new_from_icon_name("edit-undo-symbolic");
    GtkWidget *redo_button      = gtk_button_new_from_icon_name("edit-redo-symbolic");
    GtkWidget *load_more_button = gtk_button_new_with_label("Load More");

    gtk_widget_add_css_class(new_button,  "flat");
    gtk_widget_add_css_class(undo_button, "flat");
    gtk_widget_add_css_class(redo_button, "flat");

    gtk_widget_set_tooltip_text(new_button,       "New file (Ctrl+N)");
    gtk_widget_set_tooltip_text(undo_button,      "Undo (Ctrl+Z)");
    gtk_widget_set_tooltip_text(redo_button,      "Redo (Ctrl+Shift+Z)");
    gtk_widget_set_tooltip_text(load_more_button, "Load next chunk");

    gtk_header_bar_pack_start(GTK_HEADER_BAR(title_bar), new_button);
    gtk_header_bar_pack_start(GTK_HEADER_BAR(title_bar), undo_button);
    gtk_header_bar_pack_start(GTK_HEADER_BAR(title_bar), redo_button);
    gtk_header_bar_pack_end(GTK_HEADER_BAR(title_bar),   load_more_button);

    /* ── Editor area: gutter + text view ── */
    GtkWidget *editor_area = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_vexpand(editor_area, TRUE);

    GtkWidget *line_number_area = gtk_drawing_area_new();
    gtk_widget_add_css_class(line_number_area, "line-numbers");
    gtk_widget_set_size_request(line_number_area, 52, -1);

    GtkWidget *scroller = gtk_scrolled_window_new();
    gtk_widget_set_hexpand(scroller, TRUE);
    gtk_widget_set_vexpand(scroller, TRUE);
    gtk_scrolled_window_set_has_frame(GTK_SCROLLED_WINDOW(scroller), FALSE);

    GtkWidget *text_view = gtk_text_view_new();
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(text_view), GTK_WRAP_NONE);
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(text_view), TRUE);
    gtk_text_view_set_left_margin(GTK_TEXT_VIEW(text_view), 10);
    gtk_text_view_set_right_margin(GTK_TEXT_VIEW(text_view), 10);
    gtk_text_view_set_top_margin(GTK_TEXT_VIEW(text_view), 10);
    gtk_text_view_set_bottom_margin(GTK_TEXT_VIEW(text_view), 10);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller), text_view);

    gtk_box_append(GTK_BOX(editor_area), line_number_area);
    gtk_box_append(GTK_BOX(editor_area), scroller);

    /* ── Find / replace bar ── */
    GtkWidget *find_bar       = gtk_search_bar_new();
    GtkWidget *find_bar_inner = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(find_bar_inner, "find-bar-inner");

    GtkWidget *find_label         = gtk_label_new("Find:");
    GtkWidget *find_entry         = gtk_entry_new();
    GtkWidget *prev_button        = gtk_button_new_from_icon_name("go-up-symbolic");
    GtkWidget *next_button        = gtk_button_new_from_icon_name("go-down-symbolic");
    GtkWidget *replace_label      = gtk_label_new("Replace:");
    GtkWidget *replace_entry      = gtk_entry_new();
    GtkWidget *replace_button     = gtk_button_new_with_label("Replace");
    GtkWidget *replace_all_button = gtk_button_new_with_label("All");

    gtk_widget_set_tooltip_text(prev_button, "Previous match (Ctrl+Shift+G)");
    gtk_widget_set_tooltip_text(next_button, "Next match (Ctrl+G)");
    gtk_entry_set_placeholder_text(GTK_ENTRY(find_entry),    "Search…");
    gtk_entry_set_placeholder_text(GTK_ENTRY(replace_entry), "Replace with…");
    gtk_widget_add_css_class(prev_button, "flat");
    gtk_widget_add_css_class(next_button, "flat");

    gtk_box_append(GTK_BOX(find_bar_inner), find_label);
    gtk_box_append(GTK_BOX(find_bar_inner), find_entry);
    gtk_box_append(GTK_BOX(find_bar_inner), prev_button);
    gtk_box_append(GTK_BOX(find_bar_inner), next_button);
    gtk_box_append(GTK_BOX(find_bar_inner), replace_label);
    gtk_box_append(GTK_BOX(find_bar_inner), replace_entry);
    gtk_box_append(GTK_BOX(find_bar_inner), replace_button);
    gtk_box_append(GTK_BOX(find_bar_inner), replace_all_button);

    gtk_search_bar_set_child(GTK_SEARCH_BAR(find_bar), find_bar_inner);
    gtk_search_bar_connect_entry(GTK_SEARCH_BAR(find_bar),
                                  GTK_EDITABLE(find_entry));
    gtk_search_bar_set_search_mode(GTK_SEARCH_BAR(find_bar), FALSE);

    /* ── Status bar ── */
    GtkWidget *status_label = gtk_label_new("Ready.");
    GtkWidget *stats_label  = gtk_label_new("Ln 1, Col 1  |  0 words  |  1 line");
    GtkWidget *status_bar   = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(status_bar, "editor-status");
    gtk_label_set_xalign(GTK_LABEL(status_label), 0.0f);
    gtk_label_set_xalign(GTK_LABEL(stats_label),  1.0f);
    gtk_widget_set_hexpand(status_label, TRUE);
    gtk_box_append(GTK_BOX(status_bar), status_label);
    gtk_box_append(GTK_BOX(status_bar), stats_label);

    gtk_box_append(GTK_BOX(root), editor_area);
    gtk_box_append(GTK_BOX(root), find_bar);
    gtk_box_append(GTK_BOX(root), status_bar);
    gtk_window_set_child(GTK_WINDOW(window), root);

    /* ── Buffer & tags ── */
    GtkTextBuffer *buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(text_view));

    GtkTextTag *current_line_tag =
        gtk_text_buffer_create_tag(buffer, "current-line",
                                    "background", "#e8f0fe", NULL);
    GtkTextTag *search_tag =
        gtk_text_buffer_create_tag(buffer, "search-match",
                                    "background", "#FFFF00",
                                    "foreground", "#000000", NULL);

    /* ── AppWidgets ── */
    AppWidgets *app = g_new0(AppWidgets, 1);
    app->window           = GTK_WINDOW(window);
    app->buffer           = buffer;
    app->text_view        = text_view;
    app->status_label     = GTK_LABEL(status_label);
    app->stats_label      = GTK_LABEL(stats_label);
    app->file_label       = GTK_LABEL(file_label);
    app->load_more_button = load_more_button;
    app->line_number_area = line_number_area;
    app->piece_table      = piece_table_new();
    app->rendered_text_cache = g_string_new(NULL);
    app->history          = history_new();
    app->find_bar         = find_bar;
    app->find_entry       = GTK_ENTRY(find_entry);
    app->replace_entry    = GTK_ENTRY(replace_entry);
    app->search_tag       = search_tag;
    app->current_line_tag = current_line_tag;
    app->autocorrect_enabled = TRUE;

    /* ── Initialise features & highlighting ── */
    features_init(app);
    highlight_init(app);

    /* ── Build hamburger menu (sets app->recent_files_box, connects signals) ── */
    GtkWidget *menu_button = build_hamburger_menu(app);
    gtk_header_bar_pack_end(GTK_HEADER_BAR(title_bar), menu_button);

    /* ── Post-menu setup ── */
    rebuild_recent_files_menu(app);

    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(line_number_area),
                                    draw_line_numbers, app, NULL);
    set_load_more_available(app, FALSE);
    update_window_title(app);

    /* ── Sync gutter with scroll ── */
    GtkAdjustment *vadj =
        gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(text_view));
    g_signal_connect(vadj, "value-changed", G_CALLBACK(on_scroll_changed), app);

    /* ── Key controller ── */
    GtkEventController *key_controller = gtk_event_controller_key_new();
    gtk_widget_add_controller(window, key_controller);

    /* ── Signals ── */
    g_signal_connect(app->buffer, "changed",      G_CALLBACK(on_buffer_changed),      app);
    g_signal_connect(app->buffer, "mark-set",     G_CALLBACK(on_cursor_moved),        app);
    g_signal_connect_after(app->buffer, "insert-text",
                            G_CALLBACK(autocorrect_on_insert), app);

    g_signal_connect(new_button,       "clicked", G_CALLBACK(on_new_clicked),          app);
    g_signal_connect(undo_button,      "clicked", G_CALLBACK(on_undo_clicked),         app);
    g_signal_connect(redo_button,      "clicked", G_CALLBACK(on_redo_clicked),         app);
    g_signal_connect(load_more_button, "clicked", G_CALLBACK(on_load_more_clicked),    app);

    g_signal_connect(prev_button,        "clicked",  G_CALLBACK(on_find_prev_clicked),      app);
    g_signal_connect(next_button,        "clicked",  G_CALLBACK(on_find_next_clicked),      app);
    g_signal_connect(replace_button,     "clicked",  G_CALLBACK(on_replace_clicked),        app);
    g_signal_connect(replace_all_button, "clicked",  G_CALLBACK(on_replace_all_clicked),    app);
    g_signal_connect(find_entry,         "activate", G_CALLBACK(on_find_entry_activate),    app);
    g_signal_connect(replace_entry,      "activate", G_CALLBACK(on_replace_entry_activate), app);

    g_signal_connect(key_controller, "key-pressed",
                     G_CALLBACK(on_key_pressed), app);
    g_signal_connect(window, "close-request",
                     G_CALLBACK(on_window_close_request), app);

    g_object_set_data_full(G_OBJECT(window), "app-widgets", app,
                            free_app_widgets);

    gtk_window_present(GTK_WINDOW(window));
}
