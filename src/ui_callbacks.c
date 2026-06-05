#include "ui_callbacks.h"
#include "autocorrect.h"
#include "features.h"
#include "highlight.h"
#include "history.h"
#include "search.h"
#include "tabs.h"

#include <pango/pangocairo.h>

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

void draw_line_numbers(GtkDrawingArea *area, cairo_t *cr,
                       int width, int height, gpointer user_data) {
    (void)area;
    AppWidgets   *app   = user_data;
    GtkTextView  *view  = GTK_TEXT_VIEW(app->text_view);
    GtkAdjustment *vadj =
        gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(view));
    gdouble scroll_y = gtk_adjustment_get_value(vadj);

    if (app->dark_mode) {
        cairo_set_source_rgb(cr, 0.18, 0.18, 0.18);
    } else {
        cairo_set_source_rgb(cr, 0.94, 0.94, 0.94);
    }
    cairo_paint(cr);
    if (app->dark_mode) {
        cairo_set_source_rgb(cr, 0.35, 0.35, 0.35);
    } else {
        cairo_set_source_rgb(cr, 0.80, 0.80, 0.80);
    }
    cairo_set_line_width(cr, 1.0);
    cairo_move_to(cr, width - 0.5, 0);
    cairo_line_to(cr, width - 0.5, height);
    cairo_stroke(cr);

    GtkTextIter iter;
    gtk_text_view_get_line_at_y(view, &iter, (gint)scroll_y, NULL);

    PangoLayout *layout =
        gtk_widget_create_pango_layout(GTK_WIDGET(view), NULL);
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

        if (app->dark_mode)
            cairo_set_source_rgb(cr, 0.65, 0.65, 0.65);
        else
            cairo_set_source_rgb(cr, 0.47, 0.47, 0.47);
        cairo_move_to(cr, (gdouble)(width - tw - 8), draw_y + 2.0);
        pango_cairo_show_layout(cr, layout);

        if (!gtk_text_iter_forward_line(&iter)) break;
    }

    g_object_unref(layout);
}

/* ---- Scroll sync (legacy, kept for ABI compat) --------------------------- */

void on_scroll_changed(GtkAdjustment *adj, gpointer user_data) {
    (void)adj;
    AppWidgets *app = user_data;
    gtk_widget_queue_draw(app->line_number_area);
}

/* ---- Buffer / cursor callbacks ------------------------------------------- */

void on_buffer_changed(GtkTextBuffer *buffer, gpointer user_data) {
    (void)buffer;
    AppWidgets *app = user_data;
    if (app->ignore_buffer_changes) return;
    sync_piece_table_with_buffer(app);
    set_modified(app, TRUE);
    update_stats(app);
    update_current_line_highlight(app);
    highlight_schedule(app);
    gtk_widget_queue_draw(app->line_number_area);
}

void on_cursor_moved(GtkTextBuffer *buffer, GtkTextIter *location,
                     GtkTextMark *mark, gpointer user_data) {
    (void)location;
    if (mark != gtk_text_buffer_get_insert(buffer)) return;
    AppWidgets *app = user_data;
    update_stats(app);
    update_current_line_highlight(app);
}

/* ---- Toolbar button callbacks -------------------------------------------- */

void on_load_more_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    load_next_chunk(user_data, TRUE);
}

void on_new_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    run_or_defer_action(user_data, PENDING_ACTION_NEW);
}

void on_new_tab_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    tab_new(user_data);
}

void on_undo_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    perform_undo(user_data);
}

void on_redo_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    perform_redo(user_data);
}

/* ---- Find / replace callbacks -------------------------------------------- */

void on_find_next_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    search_find_next(user_data);
}

void on_find_prev_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    search_find_prev(user_data);
}

void on_replace_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    search_replace_current(user_data);
}

void on_replace_all_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    search_replace_all(user_data);
}

void on_find_entry_activate(GtkEntry *entry, gpointer user_data) {
    (void)entry;
    search_find_next(user_data);
}

void on_replace_entry_activate(GtkEntry *entry, gpointer user_data) {
    (void)entry;
    search_replace_current(user_data);
}

void on_case_insensitive_toggled(GtkToggleButton *btn, gpointer user_data) {
    AppWidgets *app = user_data;
    app->search_case_insensitive = gtk_toggle_button_get_active(btn);
    set_status(app, app->search_case_insensitive
               ? "Case-insensitive search on."
               : "Case-sensitive search on.");
}

/* ---- Drag and drop ------------------------------------------------------- */

gboolean on_file_dropped(GtkDropTarget *target, const GValue *value,
                          gdouble x, gdouble y, gpointer user_data) {
    (void)target;
    (void)x;
    (void)y;
    AppWidgets *app = user_data;

    if (!G_VALUE_HOLDS(value, G_TYPE_FILE)) return FALSE;

    GFile *file = g_value_get_object(value);
    if (app->pending_recent_file) g_object_unref(app->pending_recent_file);
    app->pending_recent_file = g_object_ref(file);
    run_or_defer_action(app, PENDING_ACTION_OPEN_RECENT);
    return TRUE;
}

/* ---- Go to Line ---------------------------------------------------------- */

typedef struct {
    AppWidgets    *app;
    GtkSpinButton *spin;
    GtkWindow     *dialog;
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

    GtkWidget *spin =
        gtk_spin_button_new_with_range(1.0, (gdouble)total, 1.0);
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
    gtk_widget_set_hexpand(go_b,     TRUE);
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

    g_signal_connect(go_b,    "clicked",  G_CALLBACK(on_goto_go_clicked),    data);
    g_signal_connect(spin,    "activate", G_CALLBACK(on_goto_spin_activate), data);
    g_signal_connect_swapped(cancel_b, "clicked",
                              G_CALLBACK(gtk_window_destroy), dialog);

    gtk_window_present(GTK_WINDOW(dialog));
}

/* ---- Keyboard handler ---------------------------------------------------- */

gboolean on_key_pressed(GtkEventControllerKey *controller, guint keyval,
                         guint keycode, GdkModifierType state,
                         gpointer user_data) {
    (void)controller;
    (void)keycode;

    AppWidgets *app   = user_data;
    guint lower       = gdk_keyval_to_lower(keyval);
    gboolean ctrl     = (state & GDK_CONTROL_MASK) != 0;
    gboolean shift    = (state & GDK_SHIFT_MASK)   != 0;

    if (lower == GDK_KEY_Escape) {
        if (gtk_search_bar_get_search_mode(GTK_SEARCH_BAR(app->find_bar))) {
            gtk_search_bar_set_search_mode(GTK_SEARCH_BAR(app->find_bar), FALSE);
            return TRUE;
        }
        return FALSE;
    }

    /* ── Auto-indent: Enter key ── */
    if (!ctrl && !shift &&
        (lower == GDK_KEY_Return || lower == GDK_KEY_KP_Enter)) {
        if (!app->read_only && gtk_widget_has_focus(app->text_view)) {
            GtkTextMark *insert = gtk_text_buffer_get_insert(app->buffer);
            GtkTextIter cursor;
            gtk_text_buffer_get_iter_at_mark(app->buffer, &cursor, insert);

            /* Start of the current line */
            GtkTextIter line_start = cursor;
            gtk_text_iter_set_line_offset(&line_start, 0);

            /* Walk forward to the first non-whitespace character */
            GtkTextIter ws_end = line_start;
            while (!gtk_text_iter_equal(&ws_end, &cursor)) {
                gunichar ch = gtk_text_iter_get_char(&ws_end);
                if (ch != ' ' && ch != '\t') break;
                if (!gtk_text_iter_forward_char(&ws_end)) break;
            }

            gchar *indent = gtk_text_buffer_get_text(
                app->buffer, &line_start, &ws_end, FALSE);

            gtk_text_buffer_begin_user_action(app->buffer);
            gtk_text_buffer_insert_at_cursor(app->buffer, "\n", -1);
            if (indent[0] != '\0')
                gtk_text_buffer_insert_at_cursor(app->buffer, indent, -1);
            gtk_text_buffer_end_user_action(app->buffer);
            g_free(indent);
            return TRUE;
        }
        return FALSE;
    }

    if (!ctrl) return FALSE;

    switch (lower) {
    case GDK_KEY_n:
        run_or_defer_action(app, PENDING_ACTION_NEW);   return TRUE;
    case GDK_KEY_o:
        run_or_defer_action(app, PENDING_ACTION_OPEN);  return TRUE;
    case GDK_KEY_q:
        run_or_defer_action(app, PENDING_ACTION_QUIT);  return TRUE;
    case GDK_KEY_t:
        tab_new(app);                                    return TRUE;
    case GDK_KEY_w:
        tab_close(app, app->current_tab_idx);            return TRUE;
    case GDK_KEY_s:
        if (shift)
            show_save_dialog(app, "Save File As");
        else if (app->current_file != NULL)
            save_buffer_to_file(app, app->current_file);
        else
            show_save_dialog(app, "Save File");
        return TRUE;
    case GDK_KEY_z:
        if (shift) perform_redo(app); else perform_undo(app);
        return TRUE;
    case GDK_KEY_y:
        perform_redo(app);    return TRUE;
    case GDK_KEY_f:
        gtk_search_bar_set_search_mode(GTK_SEARCH_BAR(app->find_bar), TRUE);
        gtk_widget_grab_focus(GTK_WIDGET(app->find_entry));
        return TRUE;
    case GDK_KEY_g:
        if (shift) search_find_prev(app); else search_find_next(app);
        return TRUE;
    case GDK_KEY_l:
        goto_line_dialog(app);   return TRUE;

    case GDK_KEY_equal:
    case GDK_KEY_plus:
        apply_zoom(app, +1);     return TRUE;
    case GDK_KEY_minus:
        apply_zoom(app, -1);     return TRUE;
    default:
        return FALSE;
    }
}

gboolean on_window_close_request(GtkWindow *window, gpointer user_data) {
    (void)window;
    AppWidgets *app = user_data;
    if (app->allow_window_close || !app->is_modified) return FALSE;
    show_unsaved_changes_dialog(app, PENDING_ACTION_QUIT);
    return TRUE;
}
