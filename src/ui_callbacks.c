#include "ui_callbacks.h"
#include "autocorrect.h"
#include "features.h"
#include "highlight.h"
#include "history.h"
#include "search.h"
#include "tabs.h"

#include <pango/pangocairo.h>

/* Forward declarations for static helpers defined later in this file */
static gboolean handle_block_indent(AppWidgets *app, gboolean dedent);
static gboolean handle_comment_toggle(AppWidgets *app);
static void     update_bracket_match(AppWidgets *app);
static void configure_line_number_layout(AppWidgets *app, PangoLayout *layout);
static gint get_line_number_area_width(AppWidgets *app, gint digits);

/* Stats */

static void configure_line_number_layout(AppWidgets *app, PangoLayout *layout) {
    PangoFontDescription *desc = pango_font_description_new();

    pango_font_description_set_family(
        desc,
        app->font_family != NULL ? app->font_family : "Monospace"
    );
    pango_font_description_set_size(desc, MAX(app->font_size, 6) * PANGO_SCALE);
    pango_layout_set_font_description(layout, desc);
    pango_font_description_free(desc);
}

static gint get_line_number_area_width(AppWidgets *app, gint digits) {
    PangoLayout *layout;
    gchar *sample;
    gint width = 52;
    gint text_width = 0;
    gint text_height = 0;

    if (app->text_view == NULL) {
        return width;
    }

    layout = gtk_widget_create_pango_layout(GTK_WIDGET(app->text_view), NULL);
    configure_line_number_layout(app, layout);
    sample = g_strnfill(MAX(digits, 1), '8');
    pango_layout_set_text(layout, sample, -1);
    pango_layout_get_pixel_size(layout, &text_width, &text_height);
    width = MAX(width, text_width + 16);
    g_free(sample);
    g_object_unref(layout);
    return width;
}

void update_stats(AppWidgets *app) {
    GtkTextMark *insert = gtk_text_buffer_get_insert(app->buffer);
    GtkTextIter  cursor;
    const gchar *line_suffix = "";
    gsize visible_line_count;
    gsize gutter_last_line;
    gint gutter_digits = 1;
    gtk_text_buffer_get_iter_at_mark(app->buffer, &cursor, insert);

    gint line        = gtk_text_iter_get_line(&cursor) + (gint)app->buffer_first_line_number;
    gint col         = gtk_text_iter_get_line_offset(&cursor) + 1;
    gint total_lines = gtk_text_buffer_get_line_count(app->buffer);

    if (app->virtual_window_active) {
        if (app->line_index_complete && app->line_index_offsets != NULL) {
            total_lines = (gint)app->line_index_offsets->len;
        } else {
            total_lines += (gint)app->buffer_first_line_number - 1;
            line_suffix = "+";
        }
    }

    visible_line_count = MAX((gsize)gtk_text_buffer_get_line_count(app->buffer), (gsize)1);
    gutter_last_line = app->buffer_first_line_number + visible_line_count - 1;

    while (gutter_last_line >= 10) {
        gutter_last_line /= 10;
        gutter_digits++;
    }

    if (app->line_number_area != NULL) {
        gtk_widget_set_size_request(app->line_number_area,
                                    get_line_number_area_width(app, gutter_digits),
                                    -1);
    }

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
        "Ln %d, Col %d  |  %d %s  |  %d%s %s",
        line, col,
        words, words == 1 ? "word" : "words",
        total_lines,
        line_suffix,
        (total_lines == 1 && line_suffix[0] == '\0') ? "line" : "lines");
    gtk_label_set_text(app->stats_label, stats);
    g_free(stats);
}

/* Line-number gutter */

void draw_line_numbers(GtkDrawingArea *area, cairo_t *cr,
                       int width, int height, gpointer user_data) {
    (void)area;
    AppWidgets   *app   = user_data;
    GtkTextView  *view  = GTK_TEXT_VIEW(app->text_view);
    GtkAdjustment *vadj =
        gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(view));
    gdouble scroll_y = gtk_adjustment_get_value(vadj);
    gdouble content_top_offset = (gdouble)gtk_text_view_get_top_margin(view);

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
    configure_line_number_layout(app, layout);

    while (TRUE) {
        gint y, line_height;
        gdouble draw_y;
        gtk_text_view_get_line_yrange(view, &iter, &y, &line_height);
        draw_y = (gdouble)y - scroll_y;
        if (draw_y >= (gdouble)height) break;

        gchar *num = g_strdup_printf("%zu",
                                     app->buffer_first_line_number +
                                     (gsize)gtk_text_iter_get_line(&iter));
        pango_layout_set_text(layout, num, -1);
        g_free(num);

        int tw, th;
        (void)th;
        pango_layout_get_pixel_size(layout, &tw, &th);

        if (app->dark_mode)
            cairo_set_source_rgb(cr, 0.65, 0.65, 0.65);
        else
            cairo_set_source_rgb(cr, 0.47, 0.47, 0.47);
        cairo_move_to(cr, (gdouble)(width - tw - 8),
                      draw_y + content_top_offset);
        pango_cairo_show_layout(cr, layout);

        if (!gtk_text_iter_forward_line(&iter)) break;
    }

    g_object_unref(layout);
}

/* Scroll sync */

void on_scroll_changed(GtkAdjustment *adj, gpointer user_data) {
    (void)adj;
    AppWidgets *app = user_data;
    gtk_widget_queue_draw(app->line_number_area);
}

/* Buffer / cursor callbacks */

void on_buffer_changed(GtkTextBuffer *buffer, gpointer user_data) {
    (void)buffer;
    AppWidgets *app = user_data;
    if (app->ignore_buffer_changes) return;
    app->has_search_match = FALSE;
    app->search_match_start_offset = -1;
    app->search_match_end_offset = -1;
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
    update_bracket_match(app);
}

/* Toolbar button callbacks */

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

/* Find / replace callbacks */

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

/* Drag and drop */

gboolean on_file_dropped(GtkDropTarget *target, const GValue *value,
                          gdouble x, gdouble y, gpointer user_data) {
    (void)target;
    (void)x;
    (void)y;
    AppWidgets *app = user_data;

    if (!G_VALUE_HOLDS(value, G_TYPE_FILE)) return FALSE;

    GFile *file = g_value_get_object(value);
    gchar *path = g_file_get_path(file);
    if (path == NULL) return FALSE;
    g_free(app->pending_recent_file);
    app->pending_recent_file = path;
    run_or_defer_action(app, PENDING_ACTION_OPEN_RECENT);
    return TRUE;
}

/* Go to Line */

typedef struct {
    AppWidgets    *app;
    GtkSpinButton *spin;
    GtkWindow     *dialog;
} GotoLineData;

static void do_goto_line(GotoLineData *data) {
    gsize requested_line = (gsize)MAX(gtk_spin_button_get_value_as_int(data->spin), 1);
    gboolean cancelled = FALSE;
    gsize visible_start;
    gsize visible_end;

    if (!goto_line_windowed(data->app, requested_line,
                            "Loading the requested line...", &cancelled)) {
        set_status(data->app, "Go to Line canceled.");
        return;
    }

    visible_start = data->app->buffer_first_line_number;
    visible_end = visible_start +
                  (gsize)MAX(gtk_text_buffer_get_line_count(data->app->buffer), 1) - 1;

    gint line_num = (gint)(requested_line - visible_start);
    gint total    = MAX(gtk_text_buffer_get_line_count(data->app->buffer), 1);
    line_num = CLAMP(line_num, 0, total - 1);

    GtkTextIter iter;
    gtk_text_buffer_get_iter_at_line(data->app->buffer, &iter, line_num);
    gtk_text_buffer_place_cursor(data->app->buffer, &iter);
    gtk_text_view_scroll_to_iter(GTK_TEXT_VIEW(data->app->text_view),
                                  &iter, 0.0, TRUE, 0.0, 0.15);
    gtk_widget_grab_focus(data->app->text_view);

    if (requested_line > visible_end) {
        gchar *message = g_strdup_printf(
            "Line %zu is past the end of the file. Moved to line %zu.",
            requested_line,
            visible_end
        );
        set_status(data->app, message);
        g_free(message);
    }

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

    gdouble max_line = (app->lazy_stream != NULL || app->virtual_window_active)
                       ? (gdouble)G_MAXINT
                       : (gdouble)MAX(gtk_text_buffer_get_line_count(app->buffer), 1);
    GtkWidget *lbl  = gtk_label_new("Line number:");
    gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);

    GtkWidget *spin =
        gtk_spin_button_new_with_range(1.0, max_line, 1.0);
    gtk_spin_button_set_digits(GTK_SPIN_BUTTON(spin), 0);

    GtkTextMark *ins = gtk_text_buffer_get_insert(app->buffer);
    GtkTextIter  cur;
    gtk_text_buffer_get_iter_at_mark(app->buffer, &cur, ins);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(spin),
                               (gdouble)(app->buffer_first_line_number +
                               (gsize)gtk_text_iter_get_line(&cur)));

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

/* Auto-close brackets / quotes */

typedef struct {
    guint    open_key;
    guint    close_key;
    gunichar open_ch;
    gunichar close_ch;
} Pair;

static const Pair AUTO_PAIRS[] = {
    { GDK_KEY_parenleft,   GDK_KEY_parenright,   '(', ')' },
    { GDK_KEY_bracketleft, GDK_KEY_bracketright, '[', ']' },
    { GDK_KEY_braceleft,   GDK_KEY_braceright,   '{', '}' },
    { GDK_KEY_quotedbl,    GDK_KEY_quotedbl,      '"', '"' },
    { GDK_KEY_apostrophe,  GDK_KEY_apostrophe,   '\'','\''},
    { GDK_KEY_grave,       GDK_KEY_grave,         '`', '`' },
};
static const gint N_AUTO_PAIRS = (gint)(sizeof(AUTO_PAIRS) / sizeof(AUTO_PAIRS[0]));

/*
 * Returns TRUE and consumes the key if auto-pairing logic handled it.
 *
 * Rules:
 *  - Opening key + text selected  → wrap the selection in open+close
 *  - Opening key + no selection   → insert open+close, cursor between them
 *  - Closing key, next char = close (non-symmetric) → skip over it
 *  - Symmetric pair key, next char = same char → skip over it
 *  - Backspace between a matching pair → delete both characters
 */
static gboolean handle_auto_pair(AppWidgets *app, guint keyval) {
    if (app->read_only) return FALSE;
    if (!gtk_widget_has_focus(app->text_view)) return FALSE;

    /* ── Backspace: delete both chars if cursor sits between a pair ── */
    if (keyval == GDK_KEY_BackSpace) {
        GtkTextIter sel_start, sel_end;
        if (gtk_text_buffer_get_selection_bounds(app->buffer, &sel_start, &sel_end))
            return FALSE; /* let default delete the selection */

        GtkTextMark *ins = gtk_text_buffer_get_insert(app->buffer);
        GtkTextIter  cur;
        gtk_text_buffer_get_iter_at_mark(app->buffer, &cur, ins);
        if (gtk_text_iter_is_start(&cur) || gtk_text_iter_is_end(&cur))
            return FALSE;

        GtkTextIter prev = cur;
        gtk_text_iter_backward_char(&prev);
        gunichar prev_ch = gtk_text_iter_get_char(&prev);
        gunichar next_ch = gtk_text_iter_get_char(&cur);

        for (gint i = 0; i < N_AUTO_PAIRS; i++) {
            if (prev_ch == AUTO_PAIRS[i].open_ch &&
                next_ch == AUTO_PAIRS[i].close_ch) {
                GtkTextIter after = cur;
                gtk_text_iter_forward_char(&after);
                gtk_text_buffer_begin_user_action(app->buffer);
                gtk_text_buffer_delete(app->buffer, &prev, &after);
                gtk_text_buffer_end_user_action(app->buffer);
                return TRUE;
            }
        }
        return FALSE;
    }

    /* ── Find a matching pair for this keyval ── */
    const Pair *p    = NULL;
    gboolean is_open = FALSE;

    for (gint i = 0; i < N_AUTO_PAIRS; i++) {
        if (keyval == AUTO_PAIRS[i].open_key)  { p = &AUTO_PAIRS[i]; is_open = TRUE;  break; }
        if (keyval == AUTO_PAIRS[i].close_key) { p = &AUTO_PAIRS[i]; is_open = FALSE; break; }
    }
    if (!p) return FALSE;

    GtkTextMark *ins = gtk_text_buffer_get_insert(app->buffer);
    GtkTextIter  cur;
    gtk_text_buffer_get_iter_at_mark(app->buffer, &cur, ins);

    /* ── Closing key (or symmetric pair key when next char already matches):
          skip over the existing close character instead of inserting a new one ── */
    if (!is_open ||
        (p->open_ch == p->close_ch && !gtk_text_iter_is_end(&cur) &&
         gtk_text_iter_get_char(&cur) == p->close_ch)) {
        if (!gtk_text_iter_is_end(&cur) &&
            gtk_text_iter_get_char(&cur) == p->close_ch) {
            GtkTextIter after = cur;
            gtk_text_iter_forward_char(&after);
            gtk_text_buffer_place_cursor(app->buffer, &after);
            return TRUE;
        }
        if (!is_open) return FALSE; /* no matching close ahead — insert normally */
    }

    /* ── Opening key: wrap selection or insert pair ── */
    gchar open_str[8]  = {0};
    gchar close_str[8] = {0};
    g_unichar_to_utf8(p->open_ch,  open_str);
    g_unichar_to_utf8(p->close_ch, close_str);

    GtkTextIter sel_start, sel_end;
    if (gtk_text_buffer_get_selection_bounds(app->buffer, &sel_start, &sel_end)) {
        /* Wrap the selected text: open … selection … close */
        gchar *selected      = gtk_text_buffer_get_text(
            app->buffer, &sel_start, &sel_end, FALSE);
        gint   offset_start  = gtk_text_iter_get_offset(&sel_start);
        gint   sel_len       = (gint)g_utf8_strlen(selected, -1);

        gtk_text_buffer_begin_user_action(app->buffer);
        gtk_text_buffer_delete(app->buffer, &sel_start, &sel_end);

        GtkTextIter pos;
        gtk_text_buffer_get_iter_at_offset(app->buffer, &pos, offset_start);
        gtk_text_buffer_insert(app->buffer, &pos, open_str,  -1);
        gtk_text_buffer_insert(app->buffer, &pos, selected,  -1);
        gtk_text_buffer_insert(app->buffer, &pos, close_str, -1);

        /* Re-select the wrapped content (between the two inserted chars) */
        GtkTextIter new_start, new_end;
        gtk_text_buffer_get_iter_at_offset(app->buffer, &new_start, offset_start + 1);
        gtk_text_buffer_get_iter_at_offset(app->buffer, &new_end,   offset_start + 1 + sel_len);
        gtk_text_buffer_select_range(app->buffer, &new_start, &new_end);
        gtk_text_buffer_end_user_action(app->buffer);
        g_free(selected);
        return TRUE;
    }

    /* No selection: insert open+close and place cursor between them */
    gint offset = gtk_text_iter_get_offset(&cur);
    gtk_text_buffer_begin_user_action(app->buffer);
    gtk_text_buffer_insert(app->buffer, &cur, open_str,  -1);
    gtk_text_buffer_insert(app->buffer, &cur, close_str, -1);
    GtkTextIter between;
    gtk_text_buffer_get_iter_at_offset(app->buffer, &between, offset + 1);
    gtk_text_buffer_place_cursor(app->buffer, &between);
    gtk_text_buffer_end_user_action(app->buffer);
    return TRUE;
}

/* Block indent / dedent (Tab / Shift+Tab) */

static void apply_indent_lines(AppWidgets *app, gint start_line,
                                gint end_line, gboolean dedent) {
    gtk_text_buffer_begin_user_action(app->buffer);
    for (gint line = start_line; line <= end_line; line++) {
        GtkTextIter iter;
        gtk_text_buffer_get_iter_at_line(app->buffer, &iter, line);
        if (gtk_text_iter_ends_line(&iter)) continue;

        if (dedent) {
            gunichar ch = gtk_text_iter_get_char(&iter);
            if (ch == '\t') {
                GtkTextIter after = iter;
                gtk_text_iter_forward_char(&after);
                gtk_text_buffer_delete(app->buffer, &iter, &after);
            } else if (ch == ' ') {
                GtkTextIter after = iter;
                gint count = 0;
                while (count < 4 && !gtk_text_iter_ends_line(&after) &&
                       gtk_text_iter_get_char(&after) == ' ') {
                    gtk_text_iter_forward_char(&after);
                    count++;
                }
                if (count > 0)
                    gtk_text_buffer_delete(app->buffer, &iter, &after);
            }
        } else {
            gtk_text_buffer_insert(app->buffer, &iter, "\t", 1);
        }
    }
    gtk_text_buffer_end_user_action(app->buffer);
}

static gboolean handle_block_indent(AppWidgets *app, gboolean dedent) {
    if (app->read_only) return FALSE;
    if (!gtk_widget_has_focus(app->text_view)) return FALSE;

    GtkTextIter sel_start, sel_end;
    gboolean has_sel = gtk_text_buffer_get_selection_bounds(
        app->buffer, &sel_start, &sel_end);

    if (!has_sel) {
        if (!dedent) return FALSE; /* no selection + Tab → let GTK insert tab */
        GtkTextMark *ins = gtk_text_buffer_get_insert(app->buffer);
        GtkTextIter  cur;
        gtk_text_buffer_get_iter_at_mark(app->buffer, &cur, ins);
        gint line = gtk_text_iter_get_line(&cur);
        apply_indent_lines(app, line, line, TRUE);
        return TRUE;
    }

    gint start_line = gtk_text_iter_get_line(&sel_start);
    gint end_line   = gtk_text_iter_get_line(&sel_end);
    if (gtk_text_iter_get_line_offset(&sel_end) == 0 && end_line > start_line)
        end_line--;

    apply_indent_lines(app, start_line, end_line, dedent);
    return TRUE;
}

/* Comment toggle (Ctrl+/) */

static const gchar *get_comment_prefix(AppWidgets *app) {
    switch (app->highlight_lang) {
    case 2: /* HL_PYTHON */
    case 4: /* HL_SHELL  */
        return "#";
    default:
        return "//";
    }
}

static gboolean handle_comment_toggle(AppWidgets *app) {
    if (app->read_only) return FALSE;
    if (!gtk_widget_has_focus(app->text_view)) return FALSE;
    if (app->highlight_lang == 7) return FALSE; /* HL_HTML — skip */

    const gchar *pfx     = get_comment_prefix(app);
    gsize        pfx_len = strlen(pfx);

    GtkTextIter sel_start, sel_end;
    gboolean has_sel = gtk_text_buffer_get_selection_bounds(
        app->buffer, &sel_start, &sel_end);

    gint start_line, end_line;
    if (has_sel) {
        start_line = gtk_text_iter_get_line(&sel_start);
        end_line   = gtk_text_iter_get_line(&sel_end);
        if (gtk_text_iter_get_line_offset(&sel_end) == 0 && end_line > start_line)
            end_line--;
    } else {
        GtkTextMark *ins = gtk_text_buffer_get_insert(app->buffer);
        GtkTextIter  cur;
        gtk_text_buffer_get_iter_at_mark(app->buffer, &cur, ins);
        start_line = end_line = gtk_text_iter_get_line(&cur);
    }

    /* Check whether every non-empty line already starts with the prefix */
    gboolean all_commented = TRUE;
    for (gint ln = start_line; ln <= end_line && all_commented; ln++) {
        GtkTextIter it;
        gtk_text_buffer_get_iter_at_line(app->buffer, &it, ln);
        if (gtk_text_iter_ends_line(&it)) continue;

        while (!gtk_text_iter_ends_line(&it)) {
            gunichar c = gtk_text_iter_get_char(&it);
            if (c != ' ' && c != '\t') break;
            gtk_text_iter_forward_char(&it);
        }

        GtkTextIter chk = it;
        for (gsize i = 0; i < pfx_len; i++) {
            if (gtk_text_iter_ends_line(&chk)) { all_commented = FALSE; break; }
            gtk_text_iter_forward_char(&chk);
        }
        if (!all_commented) break;

        gchar *snippet = gtk_text_buffer_get_text(app->buffer, &it, &chk, FALSE);
        if (g_strcmp0(snippet, pfx) != 0) all_commented = FALSE;
        g_free(snippet);
    }

    gtk_text_buffer_begin_user_action(app->buffer);

    for (gint ln = start_line; ln <= end_line; ln++) {
        GtkTextIter it;
        gtk_text_buffer_get_iter_at_line(app->buffer, &it, ln);
        if (gtk_text_iter_ends_line(&it)) continue;

        /* Find first non-whitespace character */
        gint ws_offset = 0;
        while (!gtk_text_iter_ends_line(&it)) {
            gunichar c = gtk_text_iter_get_char(&it);
            if (c != ' ' && c != '\t') break;
            gtk_text_iter_forward_char(&it);
            ws_offset++;
        }

        if (all_commented) {
            /* Delete the comment prefix characters */
            GtkTextIter del_end = it;
            for (gsize i = 0; i < pfx_len && !gtk_text_iter_ends_line(&del_end); i++)
                gtk_text_iter_forward_char(&del_end);
            gtk_text_buffer_delete(app->buffer, &it, &del_end);

            /* After deletion, `it` points to what was right after the prefix;
               if that character is a space, remove it too */
            if (!gtk_text_iter_ends_line(&it) &&
                gtk_text_iter_get_char(&it) == ' ') {
                del_end = it;
                gtk_text_iter_forward_char(&del_end);
                gtk_text_buffer_delete(app->buffer, &it, &del_end);
            }
        } else {
            /* Insert "prefix " (with a space) before first non-whitespace */
            gchar *ins_str = g_strdup_printf("%s ", pfx);
            gtk_text_buffer_insert(app->buffer, &it, ins_str, -1);
            g_free(ins_str);
        }
    }

    gtk_text_buffer_end_user_action(app->buffer);
    return TRUE;
}

/* Bracket matching highlight */

typedef struct { gunichar open; gunichar close; } BracketPair;

static const BracketPair BPAIRS[] = {
    { '(', ')' }, { '[', ']' }, { '{', '}' }
};
static const gint N_BPAIRS = 3;

static void update_bracket_match(AppWidgets *app) {
    if (app->bracket_match_tag == NULL) return;

    GtkTextIter buf_s, buf_e;
    gtk_text_buffer_get_bounds(app->buffer, &buf_s, &buf_e);
    gtk_text_buffer_remove_tag(app->buffer, app->bracket_match_tag, &buf_s, &buf_e);

    GtkTextMark *ins = gtk_text_buffer_get_insert(app->buffer);
    GtkTextIter  cur;
    gtk_text_buffer_get_iter_at_mark(app->buffer, &cur, ins);

    gunichar ch_at = gtk_text_iter_is_end(&cur) ? 0 : gtk_text_iter_get_char(&cur);

    GtkTextIter prev = cur;
    gunichar ch_before = 0;
    if (!gtk_text_iter_is_start(&prev)) {
        gtk_text_iter_backward_char(&prev);
        ch_before = gtk_text_iter_get_char(&prev);
    }

    GtkTextIter anchor;
    gunichar open_ch = 0, close_ch = 0;
    gboolean forward = FALSE;

    for (gint i = 0; i < N_BPAIRS; i++) {
        if (ch_at == BPAIRS[i].open)   { anchor = cur;  open_ch = BPAIRS[i].open; close_ch = BPAIRS[i].close; forward = TRUE;  break; }
        if (ch_at == BPAIRS[i].close)  { anchor = cur;  open_ch = BPAIRS[i].open; close_ch = BPAIRS[i].close; forward = FALSE; break; }
        if (ch_before == BPAIRS[i].open)  { anchor = prev; open_ch = BPAIRS[i].open; close_ch = BPAIRS[i].close; forward = TRUE;  break; }
        if (ch_before == BPAIRS[i].close) { anchor = prev; open_ch = BPAIRS[i].open; close_ch = BPAIRS[i].close; forward = FALSE; break; }
    }
    if (open_ch == 0) return;

    GtkTextIter search = anchor;
    GtkTextIter match;
    gint depth = 1;
    gboolean found = FALSE;

    if (forward) {
        while (gtk_text_iter_forward_char(&search)) {
            gunichar c = gtk_text_iter_get_char(&search);
            if (c == open_ch)  depth++;
            if (c == close_ch) { if (--depth == 0) { match = search; found = TRUE; break; } }
        }
    } else {
        while (gtk_text_iter_backward_char(&search)) {
            gunichar c = gtk_text_iter_get_char(&search);
            if (c == close_ch) depth++;
            if (c == open_ch)  { if (--depth == 0) { match = search; found = TRUE; break; } }
        }
    }

    if (!found) return;

    GtkTextIter a_end = anchor; gtk_text_iter_forward_char(&a_end);
    GtkTextIter m_end = match;  gtk_text_iter_forward_char(&m_end);
    gtk_text_buffer_apply_tag(app->buffer, app->bracket_match_tag, &anchor, &a_end);
    gtk_text_buffer_apply_tag(app->buffer, app->bracket_match_tag, &match,  &m_end);
}

/* Keyboard handler */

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

    /* ── Block indent / dedent (Tab / Shift+Tab) ── */
    if (!ctrl && keyval == GDK_KEY_Tab)
        if (handle_block_indent(app, FALSE)) return TRUE;
    if (!ctrl && (keyval == GDK_KEY_ISO_Left_Tab ||
                  (shift && keyval == GDK_KEY_Tab)))
        if (handle_block_indent(app, TRUE)) return TRUE;

    /* ── Auto-close brackets/quotes (disabled when Ctrl is held) ── */
    if (!ctrl && handle_auto_pair(app, keyval)) return TRUE;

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

    /* ── F2: rename current tab ── */
    if (keyval == GDK_KEY_F2) {
        tab_rename_start(app);
        return TRUE;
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
            save_buffer_to_file_path(app, app->current_file);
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
    case GDK_KEY_slash:
        return handle_comment_toggle(app);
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
