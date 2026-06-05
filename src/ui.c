#include "app.h"
#include "autocorrect.h"
#include "features.h"
#include "highlight.h"
#include "history.h"
#include "piece_table.h"
#include "search.h"

#include <pango/pangocairo.h>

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

    gtk_css_provider_load_from_data(provider, css, -1);
    gtk_style_context_add_provider_for_display(
        display, GTK_STYLE_PROVIDER(provider),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(provider);
}

/* ---- Stats --------------------------------------------------------------- */

void update_stats(AppWidgets *app) {
    GtkTextMark *insert = gtk_text_buffer_get_insert(app->buffer);
    GtkTextIter  cursor;
    gtk_text_buffer_get_iter_at_mark(app->buffer, &cursor, insert);

    gint line        = gtk_text_iter_get_line(&cursor) + 1;
    gint col         = gtk_text_iter_get_line_offset(&cursor) + 1;
    gint total_lines = gtk_text_buffer_get_line_count(app->buffer);

    GtkTextIter bstart, bend;
    gtk_text_buffer_get_bounds(app->buffer, &bstart, &bend);
    gchar *text = gtk_text_buffer_get_text(app->buffer, &bstart, &bend, FALSE);
    gint words = 0;
    gboolean in_word = FALSE;
    for (const gchar *p = text; *p != '\0'; p = g_utf8_next_char(p)) {
        gunichar ch = g_utf8_get_char(p);
        if (g_unichar_isalnum(ch) || ch == '\'') {
            if (!in_word) { words++; in_word = TRUE; }
        } else {
            in_word = FALSE;
        }
    }
    g_free(text);

    gchar *stats = g_strdup_printf(
        "Ln %d, Col %d  |  %d %s  |  %d %s",
        line, col,
        words, words == 1 ? "word" : "words",
        total_lines, total_lines == 1 ? "line" : "lines");
    gtk_label_set_text(app->stats_label, stats);
    g_free(stats);
}

/* ---- Line-number gutter -------------------------------------------------- */

static void draw_line_numbers(GtkDrawingArea *area, cairo_t *cr,
                               int width, int height, gpointer user_data) {
    AppWidgets   *app    = user_data;
    GtkTextView  *view   = GTK_TEXT_VIEW(app->text_view);
    GtkAdjustment *vadj  =
        gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(view));
    gdouble scroll_y = gtk_adjustment_get_value(vadj);

    cairo_set_source_rgb(cr, 0.94, 0.94, 0.94);
    cairo_paint(cr);
    cairo_set_source_rgb(cr, 0.80, 0.80, 0.80);
    cairo_set_line_width(cr, 1.0);
    cairo_move_to(cr, width - 0.5, 0);
    cairo_line_to(cr, width - 0.5, height);
    cairo_stroke(cr);

    GtkTextIter iter;
    gtk_text_view_get_line_at_y(view, &iter, (gint)scroll_y, NULL);

    PangoLayout *layout = gtk_widget_create_pango_layout(GTK_WIDGET(view), NULL);
    PangoFontDescription *desc =
        pango_font_description_from_string("Monospace 9");
    pango_layout_set_font_description(layout, desc);
    pango_font_description_free(desc);

    while (TRUE) {
        gint y, line_height;
        gtk_text_view_get_line_yrange(view, &iter, &y, &line_height);
        gdouble draw_y = (gdouble)y - scroll_y;
        if (draw_y >= (gdouble)height) break;

        gchar *num = g_strdup_printf("%d",
                                      gtk_text_iter_get_line(&iter) + 1);
        pango_layout_set_text(layout, num, -1);
        g_free(num);

        int tw, th;
        (void)th;
        pango_layout_get_pixel_size(layout, &tw, &th);

        cairo_set_source_rgb(cr, 0.47, 0.47, 0.47);
        cairo_move_to(cr, (gdouble)(width - tw - 8), draw_y + 2.0);
        pango_cairo_show_layout(cr, layout);

        if (!gtk_text_iter_forward_line(&iter)) break;
    }

    g_object_unref(layout);
}

static void on_scroll_changed(GtkAdjustment *adj, gpointer user_data) {
    (void)adj;
    AppWidgets *app = user_data;
    gtk_widget_queue_draw(app->line_number_area);
}

/* ---- Buffer / cursor callbacks ------------------------------------------- */

static void on_buffer_changed(GtkTextBuffer *buffer, gpointer user_data) {
    AppWidgets *app = user_data;
    (void)buffer;
    if (app->ignore_buffer_changes) return;
    sync_piece_table_with_buffer(app);
    set_modified(app, TRUE);
    update_stats(app);
    update_current_line_highlight(app);
    highlight_schedule(app);
    gtk_widget_queue_draw(app->line_number_area);
}

static void on_cursor_moved(GtkTextBuffer *buffer, GtkTextIter *location,
                             GtkTextMark *mark, gpointer user_data) {
    (void)location;
    if (mark != gtk_text_buffer_get_insert(buffer)) return;
    AppWidgets *app = user_data;
    update_stats(app);
    update_current_line_highlight(app);
}

/* ---- Toolbar button callbacks -------------------------------------------- */

static void on_load_more_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    load_next_chunk(user_data, TRUE);
}

static void on_new_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    run_or_defer_action(user_data, PENDING_ACTION_NEW);
}

static void on_undo_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    perform_undo(user_data);
}

static void on_redo_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    perform_redo(user_data);
}

/* ---- Menu helpers -------------------------------------------------------- */

static void popdown_menu_button_popover(GtkButton *button) {
    GtkWidget *popover =
        g_object_get_data(G_OBJECT(button), "menu-popover");
    if (popover != NULL)
        gtk_popover_popdown(GTK_POPOVER(popover));
}

/* ---- Menu item callbacks ------------------------------------------------- */

static void on_menu_open_clicked(GtkButton *button, gpointer user_data) {
    popdown_menu_button_popover(button);
    run_or_defer_action(user_data, PENDING_ACTION_OPEN);
}

static void on_menu_save_clicked(GtkButton *button, gpointer user_data) {
    AppWidgets *app = user_data;
    popdown_menu_button_popover(button);
    if (app->current_file != NULL)
        save_buffer_to_file(app, app->current_file);
    else
        show_save_dialog(app, "Save File");
}

static void on_menu_save_as_clicked(GtkButton *button, gpointer user_data) {
    popdown_menu_button_popover(button);
    show_save_dialog(user_data, "Save File As");
}

static void on_menu_print_clicked(GtkButton *button, gpointer user_data) {
    popdown_menu_button_popover(button);
    print_document(user_data);
}

static void on_menu_quit_clicked(GtkButton *button, gpointer user_data) {
    popdown_menu_button_popover(button);
    run_or_defer_action(user_data, PENDING_ACTION_QUIT);
}

static void on_menu_font_clicked(GtkButton *button, gpointer user_data) {
    popdown_menu_button_popover(button);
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

static void on_word_wrap_toggled(GtkCheckButton *check, gpointer user_data) {
    toggle_word_wrap(user_data,
                     gtk_check_button_get_active(check));
}

static void on_highlight_line_toggled(GtkCheckButton *check,
                                       gpointer user_data) {
    toggle_highlight_line(user_data,
                          gtk_check_button_get_active(check));
}

static void on_dark_mode_toggled(GtkCheckButton *check, gpointer user_data) {
    toggle_dark_mode(user_data,
                     gtk_check_button_get_active(check));
}

static void on_autocorrect_toggled(GtkCheckButton *check, gpointer user_data) {
    AppWidgets *app = user_data;
    app->autocorrect_enabled = gtk_check_button_get_active(check);
    set_status(app, app->autocorrect_enabled
               ? "Autocorrect on." : "Autocorrect off.");
}

static void on_read_only_toggled(GtkCheckButton *check, gpointer user_data) {
    toggle_read_only(user_data,
                     gtk_check_button_get_active(check));
}

static void on_menu_goto_clicked(GtkButton *button, gpointer user_data) {
    popdown_menu_button_popover(button);
    goto_line_dialog(user_data);
}

static void on_syntax_highlight_toggled(GtkCheckButton *check,
                                         gpointer user_data) {
    toggle_syntax_highlight(user_data,
                            gtk_check_button_get_active(check));
}

/* ---- Find / replace callbacks -------------------------------------------- */

static void on_find_next_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    search_find_next(user_data);
}

static void on_find_prev_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    search_find_prev(user_data);
}

static void on_replace_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    search_replace_current(user_data);
}

static void on_replace_all_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    search_replace_all(user_data);
}

static void on_find_entry_activate(GtkEntry *entry, gpointer user_data) {
    (void)entry;
    search_find_next(user_data);
}

static void on_replace_entry_activate(GtkEntry *entry, gpointer user_data) {
    (void)entry;
    search_replace_current(user_data);
}

/* ---- Go to Line ---------------------------------------------------------- */

typedef struct {
    AppWidgets   *app;
    GtkSpinButton *spin;
    GtkWindow    *dialog;
} GotoLineData;

static void do_goto_line(GotoLineData *data) {
    gint line_num = (gint)gtk_spin_button_get_value(data->spin) - 1;
    gint total    = gtk_text_buffer_get_line_count(data->app->buffer);
    line_num = CLAMP(line_num, 0, total - 1);

    GtkTextIter iter;
    gtk_text_buffer_get_iter_at_line(data->app->buffer, &iter, line_num);
    gtk_text_buffer_place_cursor(data->app->buffer, &iter);
    gtk_text_view_scroll_to_iter(GTK_TEXT_VIEW(data->app->text_view),
                                  &iter, 0.1, FALSE, 0.0, 0.5);
    gtk_widget_grab_focus(data->app->text_view);
    gtk_window_destroy(data->dialog);
}

static void on_goto_go_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    do_goto_line(user_data);
}

static void on_goto_spin_activate(GtkEntry *entry, gpointer user_data) {
    (void)entry;
    do_goto_line(user_data);
}

void goto_line_dialog(AppWidgets *app) {
    GtkWidget *dialog = gtk_window_new();
    gtk_window_set_title(GTK_WINDOW(dialog), "Go to Line");
    gtk_window_set_transient_for(GTK_WINDOW(dialog), app->window);
    gtk_window_set_modal(GTK_WINDOW(dialog), TRUE);
    gtk_window_set_default_size(GTK_WINDOW(dialog), 260, -1);
    gtk_window_set_resizable(GTK_WINDOW(dialog), FALSE);

    GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_margin_top(outer, 16);
    gtk_widget_set_margin_bottom(outer, 16);
    gtk_widget_set_margin_start(outer, 16);
    gtk_widget_set_margin_end(outer, 16);

    gint total = MAX(gtk_text_buffer_get_line_count(app->buffer), 1);
    GtkWidget *lbl  = gtk_label_new("Line number:");
    gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);

    GtkWidget *spin = gtk_spin_button_new_with_range(1.0, (gdouble)total, 1.0);
    gtk_spin_button_set_digits(GTK_SPIN_BUTTON(spin), 0);

    GtkTextMark *ins = gtk_text_buffer_get_insert(app->buffer);
    GtkTextIter  cur;
    gtk_text_buffer_get_iter_at_mark(app->buffer, &cur, ins);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(spin),
                               (gdouble)(gtk_text_iter_get_line(&cur) + 1));

    GtkWidget *btn_row  = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *cancel_b = gtk_button_new_with_label("Cancel");
    GtkWidget *go_b     = gtk_button_new_with_label("Go");
    gtk_widget_add_css_class(go_b, "suggested-action");
    gtk_widget_set_hexpand(cancel_b, TRUE);
    gtk_widget_set_hexpand(go_b, TRUE);
    gtk_box_append(GTK_BOX(btn_row), cancel_b);
    gtk_box_append(GTK_BOX(btn_row), go_b);

    gtk_box_append(GTK_BOX(outer), lbl);
    gtk_box_append(GTK_BOX(outer), spin);
    gtk_box_append(GTK_BOX(outer), btn_row);
    gtk_window_set_child(GTK_WINDOW(dialog), outer);

    GotoLineData *data = g_new0(GotoLineData, 1);
    data->app    = app;
    data->spin   = GTK_SPIN_BUTTON(spin);
    data->dialog = GTK_WINDOW(dialog);
    g_object_set_data_full(G_OBJECT(dialog), "goto-data", data, g_free);

    g_signal_connect(go_b,   "clicked",  G_CALLBACK(on_goto_go_clicked),     data);
    g_signal_connect(spin,   "activate", G_CALLBACK(on_goto_spin_activate),  data);
    g_signal_connect_swapped(cancel_b, "clicked",
                              G_CALLBACK(gtk_window_destroy), dialog);

    gtk_window_present(GTK_WINDOW(dialog));
}

/* ---- Keyboard handler ---------------------------------------------------- */

static gboolean on_key_pressed(GtkEventControllerKey *controller, guint keyval,
                                guint keycode, GdkModifierType state,
                                gpointer user_data) {
    AppWidgets *app   = user_data;
    guint lower       = gdk_keyval_to_lower(keyval);
    gboolean ctrl     = (state & GDK_CONTROL_MASK) != 0;
    gboolean shift    = (state & GDK_SHIFT_MASK)   != 0;

    (void)controller;
    (void)keycode;

    if (lower == GDK_KEY_Escape) {
        if (gtk_search_bar_get_search_mode(GTK_SEARCH_BAR(app->find_bar))) {
            gtk_search_bar_set_search_mode(GTK_SEARCH_BAR(app->find_bar),
                                            FALSE);
            return TRUE;
        }
        return FALSE;
    }

    if (!ctrl) return FALSE;

    switch (lower) {
    case GDK_KEY_n:
        run_or_defer_action(app, PENDING_ACTION_NEW);
        return TRUE;
    case GDK_KEY_o:
        run_or_defer_action(app, PENDING_ACTION_OPEN);
        return TRUE;
    case GDK_KEY_q:
        run_or_defer_action(app, PENDING_ACTION_QUIT);
        return TRUE;
    case GDK_KEY_s:
        if (shift) {
            show_save_dialog(app, "Save File As");
        } else if (app->current_file != NULL) {
            save_buffer_to_file(app, app->current_file);
        } else {
            show_save_dialog(app, "Save File");
        }
        return TRUE;
    case GDK_KEY_z:
        if (shift) { perform_redo(app); } else { perform_undo(app); }
        return TRUE;
    case GDK_KEY_y:
        perform_redo(app);
        return TRUE;
    case GDK_KEY_f:
        gtk_search_bar_set_search_mode(GTK_SEARCH_BAR(app->find_bar), TRUE);
        gtk_widget_grab_focus(GTK_WIDGET(app->find_entry));
        return TRUE;
    case GDK_KEY_g:
        if (shift) { search_find_prev(app); } else { search_find_next(app); }
        return TRUE;
    case GDK_KEY_l:
        goto_line_dialog(app);
        return TRUE;
    case GDK_KEY_p:
        print_document(app);
        return TRUE;
    case GDK_KEY_equal:
    case GDK_KEY_plus:
        apply_zoom(app, +1);
        return TRUE;
    case GDK_KEY_minus:
        apply_zoom(app, -1);
        return TRUE;
    default:
        return FALSE;
    }
}

static gboolean on_window_close_request(GtkWindow *window, gpointer user_data) {
    AppWidgets *app = user_data;
    (void)window;
    if (app->allow_window_close || !app->is_modified) return FALSE;
    show_unsaved_changes_dialog(app, PENDING_ACTION_QUIT);
    return TRUE;
}

/* ---- Helper: labelled menu section --------------------------------------- */

static GtkWidget *make_menu_section_label(const gchar *text,
                                           GtkWidget *menu_popover) {
    GtkWidget *lbl = gtk_label_new(text);
    gtk_widget_add_css_class(lbl, "menu-section-label");
    gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
    g_object_set_data(G_OBJECT(lbl), "menu-popover", menu_popover);
    return lbl;
}

static GtkWidget *make_menu_button(const gchar *label,
                                    GtkWidget *menu_popover) {
    GtkWidget *btn = gtk_button_new_with_label(label);
    gtk_widget_add_css_class(btn, "flat");
    g_object_set_data(G_OBJECT(btn), "menu-popover", menu_popover);
    return btn;
}

/* ---- Window construction ------------------------------------------------- */

void activate(GtkApplication *application, gpointer user_data) {
    (void)user_data;

    GtkWidget *window = gtk_application_window_new(application);
    gtk_window_set_default_size(GTK_WINDOW(window), 960, 640);

    GtkWidget *file_label = gtk_label_new("Untitled");
    GtkWidget *title_bar  = gtk_header_bar_new();
    gtk_label_set_ellipsize(GTK_LABEL(file_label), PANGO_ELLIPSIZE_END);
    gtk_widget_set_hexpand(file_label, TRUE);
    gtk_header_bar_set_title_widget(GTK_HEADER_BAR(title_bar), file_label);
    gtk_header_bar_set_show_title_buttons(GTK_HEADER_BAR(title_bar), TRUE);
    gtk_window_set_titlebar(GTK_WINDOW(window), title_bar);

    load_editor_css(gtk_widget_get_display(window));

    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

    /* ---- Toolbar buttons ---- */
    GtkWidget *new_button       = gtk_button_new_from_icon_name("document-new-symbolic");
    GtkWidget *undo_button      = gtk_button_new_from_icon_name("edit-undo-symbolic");
    GtkWidget *redo_button      = gtk_button_new_from_icon_name("edit-redo-symbolic");
    GtkWidget *load_more_button = gtk_button_new_with_label("Load More");
    GtkWidget *menu_button      = gtk_menu_button_new();

    gtk_widget_add_css_class(new_button,  "flat");
    gtk_widget_add_css_class(undo_button, "flat");
    gtk_widget_add_css_class(redo_button, "flat");
    gtk_widget_add_css_class(menu_button, "flat");

    gtk_widget_set_tooltip_text(new_button,       "New file (Ctrl+N)");
    gtk_widget_set_tooltip_text(undo_button,      "Undo (Ctrl+Z)");
    gtk_widget_set_tooltip_text(redo_button,      "Redo (Ctrl+Shift+Z)");
    gtk_widget_set_tooltip_text(load_more_button, "Load next chunk");
    gtk_widget_set_tooltip_text(menu_button,      "More options");

    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(menu_button),
                                   "open-menu-symbolic");

    /* ---- Hamburger menu ---- */
    GtkWidget *menu_popover = gtk_popover_new();
    gtk_popover_set_has_arrow(GTK_POPOVER(menu_popover), FALSE);

    GtkWidget *menu_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(menu_box, "editor-menu");
    gtk_widget_set_size_request(menu_box, 240, -1);

    /* Wrap in a scrolled window so the menu never exceeds the screen height */
    GtkWidget *menu_scroller = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(menu_scroller),
                                    GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_max_content_height(
        GTK_SCROLLED_WINDOW(menu_scroller), 500);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(menu_scroller), menu_box);

    gtk_popover_set_child(GTK_POPOVER(menu_popover), menu_scroller);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(menu_button), menu_popover);

    /* Quick-access strip (always visible at top, no scrolling needed) */
    GtkWidget *goto_top_btn = make_menu_button("Go to Line…", menu_popover);
    GtkWidget *quit_top_btn = make_menu_button("Quit",         menu_popover);
    gtk_box_append(GTK_BOX(menu_box), goto_top_btn);
    gtk_box_append(GTK_BOX(menu_box), quit_top_btn);
    gtk_box_append(GTK_BOX(menu_box),
                   gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));

    /* File section */
    gtk_box_append(GTK_BOX(menu_box),
                   make_menu_section_label("File", menu_popover));

    GtkWidget *open_btn    = make_menu_button("Open",    menu_popover);
    GtkWidget *save_btn    = make_menu_button("Save",    menu_popover);
    GtkWidget *save_as_btn = make_menu_button("Save As", menu_popover);
    GtkWidget *print_btn   = make_menu_button("Print…",  menu_popover);
    gtk_box_append(GTK_BOX(menu_box), open_btn);
    gtk_box_append(GTK_BOX(menu_box), save_btn);
    gtk_box_append(GTK_BOX(menu_box), save_as_btn);
    gtk_box_append(GTK_BOX(menu_box), print_btn);

    /* View section */
    gtk_box_append(GTK_BOX(menu_box),
                   gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
    gtk_box_append(GTK_BOX(menu_box),
                   make_menu_section_label("View", menu_popover));

    GtkWidget *word_wrap_check     = gtk_check_button_new_with_label("Word Wrap");
    GtkWidget *highlight_check     = gtk_check_button_new_with_label("Highlight Current Line");
    GtkWidget *syntax_check        = gtk_check_button_new_with_label("Syntax Highlighting");
    GtkWidget *dark_mode_check     = gtk_check_button_new_with_label("Dark Mode");
    gtk_box_append(GTK_BOX(menu_box), word_wrap_check);
    gtk_box_append(GTK_BOX(menu_box), highlight_check);
    gtk_box_append(GTK_BOX(menu_box), syntax_check);
    gtk_box_append(GTK_BOX(menu_box), dark_mode_check);

    /* Font / Zoom section */
    gtk_box_append(GTK_BOX(menu_box),
                   gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
    gtk_box_append(GTK_BOX(menu_box),
                   make_menu_section_label("Font & Zoom", menu_popover));

    GtkWidget *font_btn     = make_menu_button("Font…",    menu_popover);
    GtkWidget *zoom_in_btn  = make_menu_button("Zoom In  (Ctrl+=)", menu_popover);
    GtkWidget *zoom_out_btn = make_menu_button("Zoom Out (Ctrl+-)", menu_popover);
    gtk_box_append(GTK_BOX(menu_box), font_btn);
    gtk_box_append(GTK_BOX(menu_box), zoom_in_btn);
    gtk_box_append(GTK_BOX(menu_box), zoom_out_btn);

    /* Editing section */
    gtk_box_append(GTK_BOX(menu_box),
                   gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
    gtk_box_append(GTK_BOX(menu_box),
                   make_menu_section_label("Editing", menu_popover));

    GtkWidget *autocorrect_check = gtk_check_button_new_with_label("Autocorrect");
    GtkWidget *read_only_check   = gtk_check_button_new_with_label("Read Only");
    gtk_box_append(GTK_BOX(menu_box), autocorrect_check);
    gtk_box_append(GTK_BOX(menu_box), read_only_check);

    /* Recent Files section */
    gtk_box_append(GTK_BOX(menu_box),
                   gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
    gtk_box_append(GTK_BOX(menu_box),
                   make_menu_section_label("Recent Files", menu_popover));

    GtkWidget *recent_files_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_box_append(GTK_BOX(menu_box), recent_files_box);

    /* Quit */
    gtk_box_append(GTK_BOX(menu_box),
                   gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
    GtkWidget *quit_btn = make_menu_button("Quit", menu_popover);
    gtk_box_append(GTK_BOX(menu_box), quit_btn);

    gtk_header_bar_pack_start(GTK_HEADER_BAR(title_bar), new_button);
    gtk_header_bar_pack_start(GTK_HEADER_BAR(title_bar), undo_button);
    gtk_header_bar_pack_start(GTK_HEADER_BAR(title_bar), redo_button);
    gtk_header_bar_pack_end(GTK_HEADER_BAR(title_bar), menu_button);
    gtk_header_bar_pack_end(GTK_HEADER_BAR(title_bar), load_more_button);

    /* ---- Editor area: gutter + text view ---- */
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

    /* ---- Find bar ---- */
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

    /* ---- Status bar ---- */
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

    /* ---- Buffer & tags ---- */
    GtkTextBuffer *buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(text_view));

    GtkTextTag *current_line_tag =
        gtk_text_buffer_create_tag(buffer, "current-line",
                                    "background", "#e8f0fe", NULL);
    GtkTextTag *search_tag =
        gtk_text_buffer_create_tag(buffer, "search-match",
                                    "background", "#FFFF00",
                                    "foreground", "#000000", NULL);

    /* ---- AppWidgets ---- */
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
    app->recent_files_box = recent_files_box;
    app->autocorrect_enabled = TRUE;

    /* Init all features (font CSS, dark mode, recent files …) */
    features_init(app);
    highlight_init(app);

    /* Default checkbox states */
    gtk_check_button_set_active(GTK_CHECK_BUTTON(autocorrect_check), TRUE);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(word_wrap_check),  FALSE);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(highlight_check),  FALSE);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(syntax_check),     TRUE);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(dark_mode_check),  FALSE);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(read_only_check),  FALSE);

    rebuild_recent_files_menu(app);

    /* Draw func set after app is ready */
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(line_number_area),
                                    draw_line_numbers, app, NULL);

    set_load_more_available(app, FALSE);
    update_window_title(app);

    /* Sync gutter with scroll */
    GtkAdjustment *vadj =
        gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(text_view));
    g_signal_connect(vadj, "value-changed", G_CALLBACK(on_scroll_changed), app);

    /* Key controller */
    GtkEventController *key_controller = gtk_event_controller_key_new();
    gtk_widget_add_controller(window, key_controller);

    /* Signals */
    g_signal_connect(app->buffer, "changed",     G_CALLBACK(on_buffer_changed), app);
    g_signal_connect(app->buffer, "mark-set",    G_CALLBACK(on_cursor_moved),   app);
    g_signal_connect_after(app->buffer, "insert-text",
                            G_CALLBACK(autocorrect_on_insert), app);

    g_signal_connect(autocorrect_check, "toggled", G_CALLBACK(on_autocorrect_toggled),      app);
    g_signal_connect(word_wrap_check,   "toggled", G_CALLBACK(on_word_wrap_toggled),         app);
    g_signal_connect(highlight_check,   "toggled", G_CALLBACK(on_highlight_line_toggled),    app);
    g_signal_connect(syntax_check,      "toggled", G_CALLBACK(on_syntax_highlight_toggled),  app);
    g_signal_connect(dark_mode_check,   "toggled", G_CALLBACK(on_dark_mode_toggled),         app);
    g_signal_connect(read_only_check,   "toggled", G_CALLBACK(on_read_only_toggled),         app);

    g_signal_connect(new_button,       "clicked", G_CALLBACK(on_new_clicked),          app);
    g_signal_connect(undo_button,      "clicked", G_CALLBACK(on_undo_clicked),         app);
    g_signal_connect(redo_button,      "clicked", G_CALLBACK(on_redo_clicked),         app);
    g_signal_connect(load_more_button, "clicked", G_CALLBACK(on_load_more_clicked),    app);
    g_signal_connect(open_btn,         "clicked", G_CALLBACK(on_menu_open_clicked),    app);
    g_signal_connect(save_btn,         "clicked", G_CALLBACK(on_menu_save_clicked),    app);
    g_signal_connect(save_as_btn,      "clicked", G_CALLBACK(on_menu_save_as_clicked), app);
    g_signal_connect(print_btn,        "clicked", G_CALLBACK(on_menu_print_clicked),   app);
    g_signal_connect(font_btn,         "clicked", G_CALLBACK(on_menu_font_clicked),    app);
    g_signal_connect(zoom_in_btn,      "clicked", G_CALLBACK(on_menu_zoom_in_clicked), app);
    g_signal_connect(zoom_out_btn,     "clicked", G_CALLBACK(on_menu_zoom_out_clicked),app);
    g_signal_connect(goto_top_btn,     "clicked", G_CALLBACK(on_menu_goto_clicked),    app);
    g_signal_connect(quit_top_btn,     "clicked", G_CALLBACK(on_menu_quit_clicked),    app);
    g_signal_connect(quit_btn,         "clicked", G_CALLBACK(on_menu_quit_clicked),    app);

    g_signal_connect(prev_button,        "clicked",  G_CALLBACK(on_find_prev_clicked),    app);
    g_signal_connect(next_button,        "clicked",  G_CALLBACK(on_find_next_clicked),    app);
    g_signal_connect(replace_button,     "clicked",  G_CALLBACK(on_replace_clicked),      app);
    g_signal_connect(replace_all_button, "clicked",  G_CALLBACK(on_replace_all_clicked),  app);
    g_signal_connect(find_entry,         "activate", G_CALLBACK(on_find_entry_activate),  app);
    g_signal_connect(replace_entry,      "activate", G_CALLBACK(on_replace_entry_activate),app);

    g_signal_connect(key_controller, "key-pressed",
                     G_CALLBACK(on_key_pressed), app);
    g_signal_connect(window, "close-request",
                     G_CALLBACK(on_window_close_request), app);
    g_object_set_data_full(G_OBJECT(window), "app-widgets", app,
                            free_app_widgets);

    gtk_window_present(GTK_WINDOW(window));
}
