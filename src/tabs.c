#include "tabs.h"
#include "autocorrect.h"
#include "features.h"
#include "highlight.h"
#include "history.h"
#include "piece_table.h"
#include "ui_callbacks.h"

#include <pango/pangocairo.h>

/* Internal helpers */

/* Copy live app convenience fields → TabData (called before switching away). */
static void tab_save(TabData *t, AppWidgets *app) {
    t->buffer                  = app->buffer;
    t->text_view               = app->text_view;
    t->line_number_area        = app->line_number_area;
    t->search_tag              = app->search_tag;
    t->has_search_match        = app->has_search_match;
    t->search_match_start_offset = app->search_match_start_offset;
    t->search_match_end_offset = app->search_match_end_offset;
    t->current_line_tag        = app->current_line_tag;
    t->bracket_match_tag       = app->bracket_match_tag;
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
    t->buffer_first_line_number = app->buffer_first_line_number;
    t->lazy_load_measured_seconds = app->lazy_load_measured_seconds;
    t->line_index_offsets      = app->line_index_offsets;
    t->line_index_scan_offset  = app->line_index_scan_offset;
    t->line_index_complete     = app->line_index_complete;
    t->virtual_window_active   = app->virtual_window_active;
    t->virtual_window_forced_read_only = app->virtual_window_forced_read_only;
    t->read_only_before_virtual_window = app->read_only_before_virtual_window;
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
    if (app->virtual_scroll_resume_id != 0) {
        g_source_remove(app->virtual_scroll_resume_id);
        app->virtual_scroll_resume_id = 0;
    }

    app->suppress_virtual_scroll_loading = FALSE;
    app->buffer                  = t->buffer;
    app->text_view               = t->text_view;
    app->line_number_area        = t->line_number_area;
    app->search_tag              = t->search_tag;
    app->has_search_match        = t->has_search_match;
    app->search_match_start_offset = t->search_match_start_offset;
    app->search_match_end_offset = t->search_match_end_offset;
    app->current_line_tag        = t->current_line_tag;
    app->bracket_match_tag       = t->bracket_match_tag;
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
    app->buffer_first_line_number = t->buffer_first_line_number;
    app->lazy_load_measured_seconds = t->lazy_load_measured_seconds;
    app->line_index_offsets      = t->line_index_offsets;
    app->line_index_scan_offset  = t->line_index_scan_offset;
    app->line_index_complete     = t->line_index_complete;
    app->virtual_window_active   = t->virtual_window_active;
    app->virtual_window_forced_read_only = t->virtual_window_forced_read_only;
    app->read_only_before_virtual_window = t->read_only_before_virtual_window;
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
    GtkWidget *line_number_area = GTK_WIDGET(user_data);
    AppWidgets *app =
        g_object_get_data(G_OBJECT(line_number_area), "tab-app");

    gtk_widget_queue_draw(line_number_area);

    if (app != NULL && app->line_number_area == line_number_area) {
        maybe_shift_virtual_window_for_scroll(app, adj);
    }
}

/* Tab header: close button */

static void on_tab_close_clicked(GtkButton *button, gpointer user_data) {
    AppWidgets *app   = user_data;
    TabData    *target = g_object_get_data(G_OBJECT(button), "tab-data");
    guint       n     = app->tabs->len;

    for (guint i = 0; i < n; i++) {
        if (g_ptr_array_index(app->tabs, i) == target) {
            tab_close(app, (gint)i);
            return;
        }
    }
}

/* Notebook switch-page handler */

void on_notebook_switch_page(GtkNotebook *nb, GtkWidget *page,
                              guint page_num, gpointer user_data) {
    (void)nb;
    (void)page;
    tab_switch(user_data, (gint)page_num);
}

/* tab_update_label */

void tab_update_label(AppWidgets *app) {
    gint idx = app->current_tab_idx;
    if (idx < 0 || idx >= (gint)app->tabs->len) return;

    TabData *t = g_ptr_array_index(app->tabs, idx);

    /* Don't overwrite the rename entry while it is open. */
    if (t->tab_entry && gtk_widget_get_visible(t->tab_entry)) return;

    gchar *base;
    if (t->tab_custom_name) {
        base = g_strdup(t->tab_custom_name);
    } else {
        base = get_document_name(app);
    }

    gchar *full = g_strdup_printf("%s%s", app->is_modified ? "● " : "", base);
    gtk_label_set_text(GTK_LABEL(t->tab_label_widget), full);
    g_free(full);
    g_free(base);
}

/* Inline rename helpers */

/* Commit whatever is currently in the rename entry. */
static void tab_rename_confirm(TabCtx *ctx) {
    TabData    *t   = ctx->t;
    AppWidgets *app = ctx->app;

    /* Guard: do nothing if the entry is already hidden (prevents double-fire
       from focus-leave after Enter key / Escape). */
    if (!t->tab_entry || !gtk_widget_get_visible(t->tab_entry)) return;

    const gchar *new_name = gtk_editable_get_text(GTK_EDITABLE(t->tab_entry));
    g_free(t->tab_custom_name);
    t->tab_custom_name =
        (new_name && *new_name != '\0') ? g_strdup(new_name) : NULL;

    /* Swap entry → label (hide entry BEFORE grabbing focus to
       prevent focus-leave from re-entering this function). */
    gtk_widget_set_visible(t->tab_entry, FALSE);
    gtk_widget_set_visible(t->tab_label_widget, TRUE);

    tab_update_label(app);
    gtk_widget_grab_focus(app->text_view);
    set_status(app, "Tab renamed.");
}

/* Discard the rename and restore the label. */
static void tab_rename_cancel(TabCtx *ctx) {
    TabData    *t   = ctx->t;
    AppWidgets *app = ctx->app;

    if (!t->tab_entry || !gtk_widget_get_visible(t->tab_entry)) return;

    gtk_widget_set_visible(t->tab_entry, FALSE);
    gtk_widget_set_visible(t->tab_label_widget, TRUE);
    gtk_widget_grab_focus(app->text_view);
}

static void on_tab_entry_activate(GtkEntry *entry, gpointer user_data) {
    (void)entry;
    tab_rename_confirm(user_data);
}

static void on_tab_entry_focus_lost(GtkEventControllerFocus *focus,
                                     gpointer user_data) {
    (void)focus;
    tab_rename_confirm(user_data);
}

static gboolean on_tab_rename_key_pressed(GtkEventControllerKey *ctrl,
                                           guint keyval, guint keycode,
                                           GdkModifierType state,
                                           gpointer user_data) {
    (void)ctrl; (void)keycode; (void)state;
    if (gdk_keyval_to_lower(keyval) == GDK_KEY_Escape) {
        tab_rename_cancel(user_data);
        return TRUE;
    }
    return FALSE;
}

/* Fill and show the rename entry for a specific TabData. */
static void start_rename_for_tab(AppWidgets *app, TabData *t) {
    const gchar *current;

    if (t->tab_custom_name) {
        current = t->tab_custom_name;
        gtk_editable_set_text(GTK_EDITABLE(t->tab_entry), current);
    } else {
        gchar *doc = get_document_name(app);
        gtk_editable_set_text(GTK_EDITABLE(t->tab_entry), doc);
        g_free(doc);
    }

    gtk_editable_select_region(GTK_EDITABLE(t->tab_entry), 0, -1);
    gtk_widget_set_visible(t->tab_label_widget, FALSE);
    gtk_widget_set_visible(t->tab_entry, TRUE);
    gtk_widget_grab_focus(t->tab_entry);
}

static void on_tab_label_double_click(GtkGestureClick *gesture, gint n_press,
                                       gdouble x, gdouble y,
                                       gpointer user_data) {
    (void)gesture; (void)x; (void)y;
    if (n_press != 2) return;

    TabCtx     *ctx = user_data;
    AppWidgets *app = ctx->app;
    TabData    *t   = ctx->t;

    /* Switch to this tab first if it isn't active. */
    for (guint i = 0; i < app->tabs->len; i++) {
        if (g_ptr_array_index(app->tabs, i) == t) {
            tab_switch(app, (gint)i);
            break;
        }
    }

    start_rename_for_tab(app, t);
}

/* Public: start rename on the current tab (e.g., from keyboard shortcut). */
void tab_rename_start(AppWidgets *app) {
    gint idx = app->current_tab_idx;
    if (idx < 0 || idx >= (gint)app->tabs->len) return;

    TabData *t = g_ptr_array_index(app->tabs, idx);
    start_rename_for_tab(app, t);
}

/* tab_new */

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

    /* Editor widgets */
    GtkWidget *line_number_area = gtk_drawing_area_new();
    gtk_widget_add_css_class(line_number_area, "line-numbers");
    gtk_widget_set_size_request(line_number_area, 52, -1);
    g_object_set_data(G_OBJECT(line_number_area), "tab-app", app);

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

    /* Buffer & tags */
    GtkTextBuffer *buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(text_view));

    GtkTextTag *current_line_tag =
        gtk_text_buffer_create_tag(buffer, "current-line",
                                    "background", "#e8f0fe", NULL);
    GtkTextTag *search_tag =
        gtk_text_buffer_create_tag(buffer, "search-match",
                                    "background", "#FFFF00",
                                    "background-full-height", TRUE,
                                    "foreground", "#000000",
                                    "underline", PANGO_UNDERLINE_SINGLE,
                                    "weight", PANGO_WEIGHT_BOLD,
                                    NULL);
    GtkTextTag *bracket_match_tag =
        gtk_text_buffer_create_tag(buffer, "bracket-match",
                                    "background", "#ffd700",
                                    "foreground", "#000000", NULL);

    /* Build TabData */
    TabData *t = g_new0(TabData, 1);
    t->editor_area         = editor_area;
    t->text_view           = text_view;
    t->line_number_area    = line_number_area;
    t->buffer              = buffer;
    t->search_tag          = search_tag;
    t->has_search_match    = FALSE;
    t->search_match_start_offset = -1;
    t->search_match_end_offset = -1;
    t->current_line_tag    = current_line_tag;
    t->bracket_match_tag   = bracket_match_tag;
    t->piece_table         = piece_table_new();
    t->rendered_text_cache = g_string_new(NULL);
    t->history             = history_new();
    t->syntax_highlight    = TRUE;
    t->highlight_lang      = 0; /* HL_NONE */
    t->is_modified         = FALSE;
    t->buffer_first_line_number = 1;

    /* Per-tab rename context (shared across all rename callbacks) */
    TabCtx *ctx = g_new(TabCtx, 1);
    ctx->app     = app;
    ctx->t       = t;
    t->rename_ctx = ctx;

    /* Tab header widgets */
    GtkWidget *tab_box   = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    GtkWidget *tab_lbl   = gtk_label_new("Untitled");
    GtkWidget *tab_entry = gtk_entry_new();
    GtkWidget *close_btn = gtk_button_new_from_icon_name("window-close-symbolic");

    /* Rename entry: hidden initially, min-width to be usable */
    gtk_widget_set_visible(tab_entry, FALSE);
    gtk_widget_set_size_request(tab_entry, 90, -1);
    gtk_widget_add_css_class(tab_entry, "tab-rename-entry");

    /* Close button */
    gtk_widget_add_css_class(close_btn, "flat");
    gtk_widget_add_css_class(close_btn, "tab-close-btn");
    gtk_widget_set_tooltip_text(close_btn, "Close tab (Ctrl+W)");
    g_object_set_data(G_OBJECT(close_btn), "tab-data", t);
    g_signal_connect(close_btn, "clicked", G_CALLBACK(on_tab_close_clicked), app);

    /* Layout: [label, entry(hidden), close] */
    gtk_box_append(GTK_BOX(tab_box), tab_lbl);
    gtk_box_append(GTK_BOX(tab_box), tab_entry);
    gtk_box_append(GTK_BOX(tab_box), close_btn);
    gtk_widget_show(tab_box);

    t->tab_box          = tab_box;
    t->tab_label_widget = tab_lbl;
    t->tab_entry        = tab_entry;

    /* Rename entry signals */
    g_signal_connect(tab_entry, "activate",
                     G_CALLBACK(on_tab_entry_activate), ctx);

    GtkEventController *entry_key = gtk_event_controller_key_new();
    g_signal_connect(entry_key, "key-pressed",
                     G_CALLBACK(on_tab_rename_key_pressed), ctx);
    gtk_widget_add_controller(tab_entry, entry_key);

    GtkEventController *entry_focus = gtk_event_controller_focus_new();
    g_signal_connect(entry_focus, "leave",
                     G_CALLBACK(on_tab_entry_focus_lost), ctx);
    gtk_widget_add_controller(tab_entry, entry_focus);

    /* Double-click gesture on the tab label to start rename */
    GtkGesture *dbl_click = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(dbl_click), 1);
    g_signal_connect(dbl_click, "pressed",
                     G_CALLBACK(on_tab_label_double_click), ctx);
    gtk_widget_add_controller(tab_lbl, GTK_EVENT_CONTROLLER(dbl_click));
    gtk_widget_set_tooltip_text(tab_lbl, "Double-click to rename");

    /* Register in tabs array and load into app */
    app->current_tab_idx = (gint)app->tabs->len;
    g_ptr_array_add(app->tabs, t);
    tab_load(app, t);

    /* Per-buffer init (needs app->buffer set) */
    highlight_init(app);

    /* Gutter draw func */
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(line_number_area),
                                    draw_line_numbers, app, NULL);

    /* Per-tab scroll → gutter (stores the widget directly, not app) */
    GtkAdjustment *vadj =
        gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(text_view));
    g_signal_connect(vadj, "value-changed",
                     G_CALLBACK(on_tab_scroll_changed), line_number_area);

    /* Buffer signals */
    tab_connect_signals(app);

    /* Add page to notebook */
    gtk_notebook_append_page(GTK_NOTEBOOK(app->notebook), editor_area, tab_box);
    gtk_notebook_set_current_page(GTK_NOTEBOOK(app->notebook),
                                   app->current_tab_idx);

    /* Refresh shared UI */
    update_window_title(app);
    update_stats(app);
    set_load_more_available(app, FALSE);
    gtk_widget_queue_draw(line_number_area);

    return t;
}

/* tab_switch */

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

/* tab_close */

static void tab_free_doc(TabData *t) {
    if (t->highlight_idle_id)   g_source_remove(t->highlight_idle_id);
    if (t->autocorrect_idle_id) g_source_remove(t->autocorrect_idle_id);
    if (t->lazy_stream)         fclose(t->lazy_stream);
    if (t->current_file)        g_free(t->current_file);
    if (t->pending_recent_file) g_free(t->pending_recent_file);
    if (t->line_index_offsets)  g_array_free(t->line_index_offsets, TRUE);
    if (t->piece_table)         piece_table_free(t->piece_table);
    if (t->rendered_text_cache) g_string_free(t->rendered_text_cache, TRUE);
    if (t->history)             history_free(t->history);
    g_free(t->tab_custom_name);
    g_free(t->rename_ctx);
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

/* tabs_cleanup */

void tabs_cleanup(AppWidgets *app) {
    if (!app->tabs) return;

    /* Sync live app state back to the current tab before freeing. */
    if (app->current_tab_idx >= 0 &&
        app->current_tab_idx < (gint)app->tabs->len) {
        TabData *curr = g_ptr_array_index(app->tabs, app->current_tab_idx);
        tab_save(curr, app);
    }

    /* Free each tab's document resources. */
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
