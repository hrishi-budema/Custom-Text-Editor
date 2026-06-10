/**
 * @file app.h
 * @brief Shared application state and cross-module editor helpers.
 */
#ifndef APP_H
#define APP_H

#include <stdio.h>
#include <gtk/gtk.h>

#ifndef G_APPLICATION_DEFAULT_FLAGS
#define G_APPLICATION_DEFAULT_FLAGS G_APPLICATION_FLAGS_NONE
#endif

typedef struct _PieceTable PieceTable;
typedef struct _UndoHistory UndoHistory;
typedef struct _AppWidgets AppWidgets;
/**
 * Called after each lazy-load chunk while a long-running operation is in progress.
 * Return `TRUE` to stop loading because the caller has seen enough data.
 */
typedef gboolean (*LazyLoadChunkObserver)(AppWidgets *app,
                                          gsize previous_loaded_line_count,
                                          gint previous_char_count,
                                          gpointer user_data);

enum {
    /** Default number of lines loaded at a time when reading large files lazily. */
    DEFAULT_LAZY_LOAD_LINES_PER_CHUNK = 200,
    /** Lower bound exposed in the UI for lazy-loading chunk size. */
    MIN_LAZY_LOAD_LINES_PER_CHUNK = 50,
    /** Upper bound exposed in the UI for lazy-loading chunk size. */
    MAX_LAZY_LOAD_LINES_PER_CHUNK = 10000
};

/** Actions that may be deferred until unsaved changes are resolved. */
typedef enum {
    PENDING_ACTION_NONE,
    PENDING_ACTION_NEW,
    PENDING_ACTION_OPEN,
    PENDING_ACTION_OPEN_RECENT,
    PENDING_ACTION_QUIT
} PendingAction;

/** Core editor state shared across the window, active tab, and feature modules. */
struct _AppWidgets {
    /* ── Window-level (shared across all tabs) ── */
    GtkWindow     *window;
    GtkLabel      *file_label;
    GtkLabel      *status_label;
    GtkLabel      *stats_label;
    GtkWidget     *load_more_button;
    GtkLabel      *load_more_eta_label;
    GtkWidget     *find_bar;
    GtkEntry      *find_entry;
    GtkEntry      *replace_entry;
    GtkWidget     *notebook;
    GPtrArray     *tabs;           /* GPtrArray of TabData* */
    gint           current_tab_idx;

    /* ── Global settings ── */
    gboolean       autocorrect_enabled;
    gboolean       dark_mode;
    gint           font_size;
    gchar         *font_family;
    GtkCssProvider *font_provider;
    gboolean       word_wrap;
    gboolean       highlight_line;
    gboolean       read_only;
    gboolean       search_case_insensitive;
    gsize          lazy_load_lines_per_chunk;
    GPtrArray     *recent_files;
    GtkWidget     *recent_files_box;

    /* ── Per-tab convenience mirrors (point at the active tab's data) ── */
    GtkTextBuffer    *buffer;
    GtkWidget        *text_view;
    GtkWidget        *line_number_area;
    PieceTable       *piece_table;
    GString          *rendered_text_cache;
    gchar            *current_file;
    FILE            *lazy_stream;
    gboolean          is_modified;
    gboolean          ignore_buffer_changes;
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
    gboolean          suppress_virtual_scroll_loading;
    guint             virtual_scroll_resume_id;
    gboolean          has_file_size;
    goffset           current_file_size_bytes;
    gboolean          has_total_ram;
    guint64           total_ram_bytes;
    gboolean          has_available_ram;
    guint64           available_ram_bytes;
    PendingAction     pending_action;
    gchar            *pending_recent_file;
    UndoHistory      *history;
    gboolean          ignore_history;
    GtkTextTag       *search_tag;
    gboolean          has_search_match;
    gint              search_match_start_offset;
    gint              search_match_end_offset;
    GtkTextTag       *current_line_tag;
    GtkTextTag       *bracket_match_tag;
    gboolean          syntax_highlight;
    gint              highlight_lang;
    guint             highlight_idle_id;
    guint             autocorrect_idle_id;
    gpointer          autocorrect_pending;
    gboolean          auto_save_enabled;
    guint             auto_save_timer_id;
};

/** Free the shared application state stored on the main window. */
void free_app_widgets(gpointer data);
/** Update the status bar message shown at the bottom of the window. */
void set_status(AppWidgets *app, const char *message);
/** Enable or disable the `Load More` controls for the active tab. */
void set_load_more_available(AppWidgets *app, gboolean available);
/** Clamp and store the number of lines loaded per lazy-load step. */
void set_lazy_load_lines_per_chunk(AppWidgets *app, gsize lines);
/** Close and discard the active lazy-load stream, if one is open. */
void clear_lazy_loader(AppWidgets *app);
/** Return the current document name as a newly allocated string. */
gchar *get_document_name(AppWidgets *app);
/** Refresh the main window title and active tab label from current file state. */
void update_window_title(AppWidgets *app);
/** Replace the current file path, handling the self-assignment case safely. */
void set_current_file_path(AppWidgets *app, const gchar *path);
/** Mark the current document as modified or clean and refresh the title. */
void set_modified(AppWidgets *app, gboolean modified);
/** Reset the active tab back to a blank untitled document. */
void create_new_document(AppWidgets *app);
/** Close the main window after marking that the close was intentional. */
void close_application(AppWidgets *app);

/**
 * Save the active buffer to disk.
 * If sparse view is active, this first restores a normal full-file view.
 *
 * @return `TRUE` when the file was written successfully.
 */
gboolean save_buffer_to_file_path(AppWidgets *app, const gchar *path);
/** Load one lazy chunk from the active file into the current buffer. */
gboolean load_next_chunk(AppWidgets *app, gboolean update_status);
/**
 * Keep loading chunks until the stream ends, the observer asks to stop,
 * or the user cancels the progress dialog.
 *
 * @return `TRUE` when the operation finished or stopped cleanly.
 */
gboolean load_chunks_with_progress(AppWidgets *app,
                                   const gchar *operation,
                                   LazyLoadChunkObserver observer,
                                   gpointer user_data,
                                   gboolean *cancelled);
/** Ensure that at least `target_line` has been loaded into a normal buffer view. */
gboolean ensure_line_loaded(AppWidgets *app,
                            gsize target_line,
                            const gchar *operation,
                            gboolean *cancelled);
/** Load the rest of the file with a progress dialog if needed. */
gboolean ensure_full_file_loaded_interactive(AppWidgets *app,
                                             const gchar *operation,
                                             gboolean *cancelled);
/**
 * Move to a target line without forcing the editor to load every earlier line.
 * This may switch into sparse read-only mode for large jumps.
 */
gboolean goto_line_windowed(AppWidgets *app,
                            gsize target_line,
                            const gchar *operation,
                            gboolean *cancelled);
/**
 * Restore a regular file view from sparse mode.
 * When `load_entire_file` is true, the whole file is loaded before returning.
 */
gboolean ensure_normal_file_view(AppWidgets *app,
                                 gboolean load_entire_file,
                                 const gchar *operation,
                                 gboolean *cancelled);
/** Shift the sparse window when the user scrolls past the loaded region. */
void maybe_shift_virtual_window_for_scroll(AppWidgets *app,
                                           GtkAdjustment *adjustment);
/** Open a file path into the active tab, using lazy loading when possible. */
void load_file_into_buffer_path(AppWidgets *app, const gchar *path);
/** Rebuild the piece table from the current visible buffer contents. */
void sync_piece_table_with_buffer(AppWidgets *app);

/** Undo the most recent editable change. */
void perform_undo(AppWidgets *app);
/** Redo the next change in the redo stack. */
void perform_redo(AppWidgets *app);

/** Continue an action that was deferred while prompting about unsaved changes. */
void continue_pending_action(AppWidgets *app);
/** Show the file-open dialog for the active window. */
void show_open_dialog(AppWidgets *app);
/** Show a save dialog using the supplied window title. */
void show_save_dialog(AppWidgets *app, const char *title);
/** Run an action immediately or defer it until unsaved changes are resolved. */
void run_or_defer_action(AppWidgets *app, PendingAction action);
/** Ask the user what to do with unsaved changes before continuing an action. */
void show_unsaved_changes_dialog(AppWidgets *app, PendingAction action);

/** Refresh the line, column, word, and line-count summary for the status bar. */
void update_stats(AppWidgets *app);
/** Show the dialog that jumps to a specific line number. */
void goto_line_dialog(AppWidgets *app);
/** Build the main window, wire up signals, and present the editor UI. */
void activate(GtkApplication *application, gpointer user_data);

#endif
