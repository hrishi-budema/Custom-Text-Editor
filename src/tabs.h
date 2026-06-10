/**
 * @file tabs.h
 * @brief Multi-tab editor state and notebook tab management.
 */
#ifndef TABS_H
#define TABS_H

#include "app.h"

/** Forward declaration so TabCtx can point at TabData. */
typedef struct _TabData TabData;

/**
 * Thin context struct shared by all per-tab rename callbacks.
 * One instance per TabData, freed in tab_free_doc().
 */
typedef struct {
    AppWidgets *app;
    TabData    *t;
} TabCtx;

/**
 * Per-tab state. One instance exists for every open editor tab.
 * When a tab is active, its fields are mirrored into AppWidgets'
 * convenience pointers (app->buffer, app->text_view, etc.).
 * When a tab is inactive, this struct is the canonical source of truth.
 */
struct _TabData {
    /* Editor widgets owned by this tab */
    GtkWidget        *editor_area;       /* hbox: gutter + scrolled text view */
    GtkWidget        *text_view;
    GtkWidget        *line_number_area;

    /* Notebook tab-header widgets */
    GtkWidget        *tab_box;           /* HBox: [label, entry(hidden), close] */
    GtkWidget        *tab_label_widget;  /* GtkLabel shown in normal state */
    GtkWidget        *tab_entry;         /* GtkEntry shown during inline rename */
    gchar            *tab_custom_name;   /* User-set name; NULL = use document name */
    TabCtx           *rename_ctx;        /* Shared context for rename callbacks */

    /* Buffer & text tags */
    GtkTextBuffer    *buffer;
    GtkTextTag       *search_tag;
    gboolean          has_search_match;
    gint              search_match_start_offset;
    gint              search_match_end_offset;
    GtkTextTag       *current_line_tag;
    GtkTextTag       *bracket_match_tag;

    /* Document model */
    PieceTable       *piece_table;
    GString          *rendered_text_cache;
    UndoHistory      *history;

    /* File state */
    gchar            *current_file;
    FILE             *lazy_stream;
    gboolean          is_modified;
    gboolean          ignore_buffer_changes;
    gboolean          ignore_history;
    gboolean          allow_window_close;
    gsize             loaded_line_count;
    gsize             buffer_first_line_number;
    gdouble           lazy_load_measured_seconds;
    GArray           *line_index_offsets;
    goffset           line_index_scan_offset;
    gboolean          line_index_complete;
    gboolean          virtual_window_active;
    gboolean          virtual_window_forced_read_only;
    gboolean          read_only_before_virtual_window;
    gboolean          has_file_size;
    goffset           current_file_size_bytes;
    gboolean          has_total_ram;
    guint64           total_ram_bytes;
    gboolean          has_available_ram;
    guint64           available_ram_bytes;

    /* Pending actions */
    PendingAction     pending_action;
    gchar            *pending_recent_file;

    /* Syntax highlighting */
    gboolean          syntax_highlight;
    gint              highlight_lang;
    guint             highlight_idle_id;

    /* Autocorrect */
    guint             autocorrect_idle_id;
    gpointer          autocorrect_pending;
};

/**
 * Create a new blank editor tab, append it to app->notebook, make it
 * active, and update all app->* convenience fields.
 * Must be called AFTER features_init().
 */
TabData *tab_new(AppWidgets *app);

/**
 * Switch the active notebook page, saving the outgoing tab first.
 * No-op if idx is already the current tab.
 */
void tab_switch(AppWidgets *app, gint idx);

/**
 * Close the tab at idx, freeing its document resources.
 * If it was the last tab, a fresh blank document is created automatically.
 */
void tab_close(AppWidgets *app, gint idx);

/**
 * Refresh the notebook tab-header label from app->current_file /
 * tab_custom_name and app->is_modified for the currently active tab.
 */
void tab_update_label(AppWidgets *app);

/**
 * Start an inline rename on the currently active tab.
 * Shows a GtkEntry in the tab header, pre-filled with the current name.
 * The user presses Enter to confirm or Escape to cancel.
 * Clicking away (focus-leave) also confirms.
 */
void tab_rename_start(AppWidgets *app);

/**
 * Save the current tab's live app->* state into its TabData, then
 * free every tab's document resources. Call from free_app_widgets().
 */
void tabs_cleanup(AppWidgets *app);

/**
 * GtkNotebook "switch-page" signal handler.
 * Calls tab_switch(app, page_num) to swap all app->* convenience fields.
 */
void on_notebook_switch_page(GtkNotebook *nb, GtkWidget *page,
                              guint page_num, gpointer user_data);

#endif
