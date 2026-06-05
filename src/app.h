#ifndef APP_H
#define APP_H

#include <gtk/gtk.h>

#ifndef G_APPLICATION_DEFAULT_FLAGS
#define G_APPLICATION_DEFAULT_FLAGS G_APPLICATION_FLAGS_NONE
#endif

typedef struct _PieceTable PieceTable;
typedef struct _UndoHistory UndoHistory;

enum {
    LAZY_LOAD_LINES_PER_CHUNK = 200
};

typedef enum {
    PENDING_ACTION_NONE,
    PENDING_ACTION_NEW,
    PENDING_ACTION_OPEN,
    PENDING_ACTION_OPEN_RECENT,
    PENDING_ACTION_QUIT
} PendingAction;

typedef struct {
    GtkWindow *window;
    GtkTextBuffer *buffer;
    GtkWidget *text_view;
    GtkLabel *status_label;
    GtkLabel *stats_label;
    GtkLabel *file_label;
    GtkWidget *load_more_button;
    GtkWidget *line_number_area;
    PieceTable *piece_table;
    GString *rendered_text_cache;
    GFile *current_file;
    GDataInputStream *lazy_stream;
    gboolean is_modified;
    gboolean ignore_buffer_changes;
    gboolean allow_window_close;
    gsize loaded_line_count;
    gboolean has_file_size;
    goffset current_file_size_bytes;
    gboolean has_total_ram;
    guint64 total_ram_bytes;
    gboolean has_available_ram;
    guint64 available_ram_bytes;
    PendingAction pending_action;

    UndoHistory *history;
    gboolean ignore_history;

    GtkWidget *find_bar;
    GtkEntry *find_entry;
    GtkEntry *replace_entry;
    GtkTextTag *search_tag;

    gboolean autocorrect_enabled;
    guint autocorrect_idle_id;
    gpointer autocorrect_pending;

    GFile *pending_recent_file;

    gboolean dark_mode;
    gint font_size;
    gchar *font_family;
    GtkCssProvider *font_provider;

    gboolean word_wrap;
    gboolean highlight_line;
    GtkTextTag *current_line_tag;
    gboolean read_only;

    GPtrArray *recent_files;
    GtkWidget *recent_files_box;

    gboolean syntax_highlight;
    gint     highlight_lang;
    guint    highlight_idle_id;
} AppWidgets;

void free_app_widgets(gpointer data);
void set_status(AppWidgets *app, const char *message);
void set_load_more_available(AppWidgets *app, gboolean available);
void clear_lazy_loader(AppWidgets *app);
gchar *get_document_name(AppWidgets *app);
void update_window_title(AppWidgets *app);
void set_current_file(AppWidgets *app, GFile *file);
void set_modified(AppWidgets *app, gboolean modified);
void create_new_document(AppWidgets *app);
void close_application(AppWidgets *app);

gboolean save_buffer_to_file(AppWidgets *app, GFile *file);
gboolean load_next_chunk(AppWidgets *app, gboolean update_status);
void load_file_into_buffer(AppWidgets *app, GFile *file);
void sync_piece_table_with_buffer(AppWidgets *app);

void perform_undo(AppWidgets *app);
void perform_redo(AppWidgets *app);

void continue_pending_action(AppWidgets *app);
void show_open_dialog(AppWidgets *app);
void show_save_dialog(AppWidgets *app, const char *title);
void run_or_defer_action(AppWidgets *app, PendingAction action);
void show_unsaved_changes_dialog(AppWidgets *app, PendingAction action);

void update_stats(AppWidgets *app);
void goto_line_dialog(AppWidgets *app);
void activate(GtkApplication *application, gpointer user_data);

#endif
