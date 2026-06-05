#include "tabs.h"
#include "autocorrect.h"
#include "features.h"
#include "highlight.h"
#include "history.h"
#include "piece_table.h"
#include "ui_callbacks.h"

#include <pango/pangocairo.h>

/* ── Internal helpers ──────────────────────────────────────────────────────── */

/* Copy live app convenience fields → TabData (called before switching away). */
static void tab_save(TabData *t, AppWidgets *app) {
    t->buffer                  = app->buffer;
    t->text_view               = app->text_view;
    t->line_number_area        = app->line_number_area;
    t->search_tag              = app->search_tag;
    t->current_line_tag        = app->current_line_tag;
    t->piece_table             = app->piece_table;
    t->rendered_text_cache     = app->rendered_text_cache;
    t->history                 = app->history;
    t->ignore_history          = app->ignore_history;
    t->current_file            = app->current_file;
    t->lazy_stream             = app->lazy_stream;
    t->is_modified             = app->is_modified;
    t->ignore_buffer_changes   = app->ignore_buffer_changes;
    t->allow_window_close      = app->allow_window_close;
    t->loaded_line_count       = app->loaded_line_count;
    t->has_file_size           = app->has_file_size;
    t->current_file_size_bytes = app->current_file_size_bytes;
    t->has_total_ram           = app->has_total_ram;
    t->total_ram_bytes         = app->total_ram_bytes;
    t->has_available_ram       = app->has_available_ram;
    t->available_ram_bytes     = app->available_ram_bytes;
    t->pending_action          = app->pending_action;
    t->pending_recent_file     = app->pending_recent_file;
    t->syntax_highlight        = app->syntax_highlight;
    t->highlight_lang          = app->highlight_lang;
    t->highlight_idle_id       = app->highlight_idle_id;
    t->autocorrect_idle_id     = app->autocorrect_idle_id;
    t->autocorrect_pending     = app->autocorrect_pending;
}

/* Copy TabData → live app convenience fields (called after switching to). */
static void tab_load(AppWidgets *app, TabData *t) {
    app->buffer                  = t->buffer;
    app->text_view               = t->text_view;
    app->line_number_area        = t->line_number_area;
    app->search_tag              = t->search_tag;
    app->current_line_tag        = t->current_line_tag;
    app->piece_table             = t->piece_table;
    app->rendered_text_cache     = t->rendered_text_cache;
    app->history                 = t->history;
    app->ignore_history          = t->ignore_history;
    app->current_file            = t->current_file;
    app->lazy_stream             = t->lazy_stream;
    app->is_modified             = t->is_modified;
    app->ignore_buffer_changes   = t->ignore_buffer_changes;
    app->allow_window_close      = t->allow_window_close;
    app->loaded_line_count       = t->loaded_line_count;
    app->has_file_size           = t->has_file_size;
    app->current_file_size_bytes = t->current_file_size_bytes;
    app->has_total_ram           = t->has_total_ram;
    app->total_ram_bytes         = t->total_ram_bytes;
    app->has_available_ram       = t->has_available_ram;
    app->available_ram_bytes     = t->available_ram_bytes;
    app->pending_action          = t->pending_action;
    app->pending_recent_file     = t->pending_recent_file;
    app->syntax_highlight        = t->syntax_highlight;
    app->highlight_lang          = t->highlight_lang;
    app->highlight_idle_id       = t->highlight_idle_id;
    app->autocorrect_idle_id     = t->autocorrect_idle_id;
    app->autocorrect_pending     = t->autocorrect_pending;
}

/* Disconnect buffer signals bound to app from the current buffer. */
static void tab_disconnect_signals(AppWidgets *app) {
    g_signal_handlers_disconnect_by_data(app->buffer, app);
}

/* Connect buffer signals to the current app->buffer. */
static void tab_connect_signals(AppWidgets *app) {
    g_signal_connect(app->buffer, "changed",
                     G_CALLBACK(on_buffer_changed), app);
    g_signal_connect(app->buffer, "mark-set",
                     G_CALLBACK(on_cursor_moved), app);
    g_signal_connect_after(app->buffer, "insert-text",
                            G_CALLBACK(autocorrect_on_insert), app);
}

/* Per-tab scroll → gutter refresh. user_data is the tab's line_number_area. */
static void on_tab_scroll_changed(GtkAdjustment *adj, gpointer user_data) {
    (void)adj;
    gtk_widget_queue_draw(GTK_WIDGET(user_data));
}

/* ── Tab header close button ───────────────────────────────────────────────── */

static void on_tab_close_clicked(GtkButton *button, gpointer user_data) {
    AppWidgets *app  = user_data;
    TabData    *target = g_object_get_data(G_OBJECT(button), "tab-data");
    guint       n    = app->tabs->len;

    for (guint i = 0; i < n; i++) {
        if (g_ptr_array_index(app->tabs, i) == target) {
            tab_close(app, (gint)i);
            return;
        }
    }
}

/* ── Notebook switch-page handler ──────────────────────────────────────────── */

void on_notebook_switch_page(GtkNotebook *nb, GtkWidget *page,
                              guint page_num, gpointer user_data) {
    (void)nb;
    (void)page;
    tab_switch(user_data, (gint)page_num);
}

/* ── tab_update_label ──────────────────────────────────────────────────────── */

void tab_update_label(AppWidgets *app) {
    gint idx = app->current_tab_idx;
    if (idx < 0 || idx >= (gint)app->tabs->len) return;

    TabData *t   = g_ptr_array_index(app->tabs, idx);
    gchar   *name = get_document_name(app);
    gchar   *full = g_strdup_printf("%s%s",
                                     app->is_modified ? "● " : "", name);
    gtk_label_set_text(GTK_LABEL(t->tab_label_widget), full);
    g_free(full);
    g_free(name);
}

/* ── tab_new ───────────────────────────────────────────────────────────────── */

TabData *tab_new(AppWidgets *app) {
    /* Save and disconnect the outgoing tab if one exists. */
    if (app->tabs->len > 0 && app->current_tab_idx >= 0) {
        TabData *old = g_ptr_array_index(app->tabs, app->current_tab_idx);
        tab_disconnect_signals(app);
        if (app->highlight_idle_id) {
            g_source_remove(app->highlight_idle_id);
            app->highlight_idle_id = 0;
        }
        autocorrect_cancel_pending(app);
        tab_save(old, app);
    }

    /* ── Editor widgets ── */
    GtkWidget *line_number_area = gtk_drawing_area_new();
    gtk_widget_add_css_class(line_number_area, "line-numbers");
    gtk_widget_set_size_request(line_number_area, 52, -1);

    GtkWidget *scroller = gtk_scrolled_window_new();
    gtk_widget_set_hexpand(scroller, TRUE);
    gtk_widget_set_vexpand(scroller, TRUE);
    gtk_scrolled_window_set_has_frame(GTK_SCROLLED_WINDOW(scroller), FALSE);

    GtkWidget *text_view = gtk_text_view_new();
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(text_view),
                                 app->word_wrap ? GTK_WRAP_WORD_CHAR : GTK_WRAP_NONE);
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(text_view), TRUE);
    gtk_text_view_set_left_margin(GTK_TEXT_VIEW(text_view), 10);
    gtk_text_view_set_right_margin(GTK_TEXT_VIEW(text_view), 10);
    gtk_text_view_set_top_margin(GTK_TEXT_VIEW(text_view), 10);
    gtk_text_view_set_bottom_margin(GTK_TEXT_VIEW(text_view), 10);
    gtk_text_view_set_editable(GTK_TEXT_VIEW(text_view), !app->read_only);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller), text_view);

    GtkWidget *editor_area = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_vexpand(editor_area, TRUE);
    gtk_box_append(GTK_BOX(editor_area), line_number_area);
    gtk_box_append(GTK_BOX(editor_area), scroller);

    /* ── Buffer & tags ── */
    GtkTextBuffer *buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(text_view));

    GtkTextTag *current_line_tag =
        gtk_text_buffer_create_tag(buffer, "current-line",
                                    "background", "#e8f0fe", NULL);
    GtkTextTag *search_tag =
        gtk_text_buffer_create_tag(buffer, "search-match",
                                    "background", "#FFFF00",
                                    "foreground", "#000000", NULL);

    /* ── Build TabData ── */
    TabData *t = g_new0(TabData, 1);
    t->editor_area         = editor_area;
    t->text_view           = text_view;
    t->line_number_area    = line_number_area;
    t->buffer              = buffer;
    t->search_tag          = search_tag;
    t->current_line_tag    = current_line_tag;
    t->piece_table         = piece_table_new();
    t->rendered_text_cache = g_string_new(NULL);
    t->history             = history_new();
    t->syntax_highlight    = TRUE;
    t->highlight_lang      = 0; /* HL_NONE */
    t->is_modified         = FALSE;

    /* ── Register in tabs array and load into app ── */
    app->current_tab_idx = (gint)app->tabs->len;
    g_ptr_array_add(app->tabs, t);
    tab_load(app, t);

    /* ── Per-buffer init (needs app->buffer set) ── */
    highlight_init(app);

    /* ── Gutter draw func (uses app for dark_mode; safe: only called visible) ── */
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(line_number_area),
                                    draw_line_numbers, app, NULL);

    /* ── Per-tab scroll → gutter (stores the widget directly, not app) ── */
    GtkAdjustment *vadj =
        gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(text_view));
    g_signal_connect(vadj, "value-changed",
                     G_CALLBACK(on_tab_scroll_changed), line_number_area);

    /* ── Buffer signals ── */
    tab_connect_signals(app);

    /* ── Notebook tab header: label + close button ── */
    GtkWidget *tab_box  = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    GtkWidget *tab_lbl  = gtk_label_new("Untitled");
    GtkWidget *close_btn = gtk_button_new_from_icon_name("window-close-symbolic");
    gtk_widget_add_css_class(close_btn, "flat");
    gtk_widget_add_css_class(close_btn, "tab-close-btn");
    gtk_widget_set_tooltip_text(close_btn, "Close tab (Ctrl+W)");
    g_object_set_data(G_OBJECT(close_btn), "tab-data", t);
    g_signal_connect(close_btn, "clicked", G_CALLBACK(on_tab_close_clicked), app);
    gtk_box_append(GTK_BOX(tab_box), tab_lbl);
    gtk_box_append(GTK_BOX(tab_box), close_btn);
    gtk_widget_show(tab_box);

    t->tab_label_widget = tab_lbl;

    /* ── Add page to notebook ── */
    gtk_notebook_append_page(GTK_NOTEBOOK(app->notebook), editor_area, tab_box);
    gtk_notebook_set_current_page(GTK_NOTEBOOK(app->notebook),
                                   app->current_tab_idx);

    /* ── Refresh shared UI ── */
    update_window_title(app);
    update_stats(app);
    set_load_more_available(app, FALSE);
    gtk_widget_queue_draw(line_number_area);

    return t;
}

/* ── tab_switch ────────────────────────────────────────────────────────────── */

void tab_switch(AppWidgets *app, gint idx) {
    if (idx < 0 || idx >= (gint)app->tabs->len) return;
    if (idx == app->current_tab_idx) return;

    /* Save outgoing tab. */
    TabData *old = g_ptr_array_index(app->tabs, app->current_tab_idx);
    tab_disconnect_signals(app);
    if (app->highlight_idle_id) {
        g_source_remove(app->highlight_idle_id);
        app->highlight_idle_id = 0;
    }
    autocorrect_cancel_pending(app);
    tab_save(old, app);

    /* Load incoming tab. */
    app->current_tab_idx = idx;
    TabData *t = g_ptr_array_index(app->tabs, idx);
    tab_load(app, t);
    tab_connect_signals(app);

    /* Sync notebook (no-op if already on this page). */
    gtk_notebook_set_current_page(GTK_NOTEBOOK(app->notebook), idx);

    /* Refresh shared UI elements. */
    update_window_title(app);
    update_stats(app);
    set_load_more_available(app, app->lazy_stream != NULL);
    gtk_widget_queue_draw(app->line_number_area);
}

/* ── tab_close ─────────────────────────────────────────────────────────────── */

static void tab_free_doc(TabData *t) {
    if (t->highlight_idle_id)   g_source_remove(t->highlight_idle_id);
    if (t->autocorrect_idle_id) g_source_remove(t->autocorrect_idle_id);
    if (t->lazy_stream) {
        g_input_stream_close(G_INPUT_STREAM(t->lazy_stream), NULL, NULL);
        g_object_unref(t->lazy_stream);
    }
    if (t->current_file)        g_object_unref(t->current_file);
    if (t->pending_recent_file) g_object_unref(t->pending_recent_file);
    if (t->piece_table)         piece_table_free(t->piece_table);
    if (t->rendered_text_cache) g_string_free(t->rendered_text_cache, TRUE);
    if (t->history)             history_free(t->history);
    g_free(t);
}

void tab_close(AppWidgets *app, gint idx) {
    if (app->tabs->len == 0) return;

    gboolean closing_current = (idx == app->current_tab_idx);
    TabData *closing = g_ptr_array_index(app->tabs, idx);

    /* If this is the last tab, just clear the document instead of closing. */
    if (app->tabs->len == 1) {
        create_new_document(app);
        return;
    }

    if (closing_current) {
        tab_disconnect_signals(app);
        if (app->highlight_idle_id) {
            g_source_remove(app->highlight_idle_id);
            app->highlight_idle_id = 0;
        }
        autocorrect_cancel_pending(app);
    } else {
        /* Cancel async ops on the inactive tab. */
        if (closing->highlight_idle_id) {
            g_source_remove(closing->highlight_idle_id);
            closing->highlight_idle_id = 0;
        }
    }

    /* Decide which tab to show after removal. */
    gint new_idx;
    if (closing_current) {
        new_idx = (idx > 0) ? idx - 1 : 0;
    } else {
        new_idx = app->current_tab_idx;
        if (idx < app->current_tab_idx) new_idx--;
    }

    /* Remove from notebook and tabs array. */
    gtk_notebook_remove_page(GTK_NOTEBOOK(app->notebook), idx);
    g_ptr_array_remove_index(app->tabs, idx);

    tab_free_doc(closing);

    /* Load the new active tab. */
    app->current_tab_idx = new_idx;
    TabData *newt = g_ptr_array_index(app->tabs, new_idx);
    tab_load(app, newt);

    if (closing_current) {
        tab_connect_signals(app);
    }

    gtk_notebook_set_current_page(GTK_NOTEBOOK(app->notebook), new_idx);

    if (closing_current) {
        update_window_title(app);
        update_stats(app);
        set_load_more_available(app, app->lazy_stream != NULL);
        gtk_widget_queue_draw(app->line_number_area);
    }
}

/* ── tabs_cleanup ──────────────────────────────────────────────────────────── */

void tabs_cleanup(AppWidgets *app) {
    if (!app->tabs) return;

    /* Sync live app state back to the current tab before freeing. */
    if (app->current_tab_idx >= 0 &&
        app->current_tab_idx < (gint)app->tabs->len) {
        TabData *curr = g_ptr_array_index(app->tabs, app->current_tab_idx);
        tab_save(curr, app);
    }

    /* Free each tab's document resources.
       The CURRENT tab's resource pointers are now in TabData (after tab_save),
       so freeing via t->* is correct for all tabs. */
    for (guint i = 0; i < app->tabs->len; i++) {
        tab_free_doc(g_ptr_array_index(app->tabs, i));
    }

    g_ptr_array_free(app->tabs, FALSE);
    app->tabs = NULL;

    /* Null convenience pointers to prevent double-free in the caller. */
    app->piece_table         = NULL;
    app->rendered_text_cache = NULL;
    app->history             = NULL;
    app->lazy_stream         = NULL;
    app->current_file        = NULL;
    app->pending_recent_file = NULL;
}
