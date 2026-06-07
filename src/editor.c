#include "app.h"
#include "autocorrect.h"
#include "features.h"
#include "highlight.h"
#include "history.h"
#include "piece_table.h"
#include "system_info.h"
#include "tabs.h"

#include <string.h>

static void set_rendered_text_cache(AppWidgets *app, const gchar *text, gsize length) {
    if (app->rendered_text_cache == NULL) {
        app->rendered_text_cache = g_string_sized_new(length);
    }

    g_string_set_size(app->rendered_text_cache, 0);

    if (length > 0) {
        g_string_append_len(app->rendered_text_cache, text, length);
    }
}

static void append_rendered_text_cache(AppWidgets *app, const gchar *text, gsize length) {
    if (app->rendered_text_cache == NULL) {
        app->rendered_text_cache = g_string_new(NULL);
    }

    if (length > 0) {
        g_string_append_len(app->rendered_text_cache, text, length);
    }
}

static gchar *build_partial_load_status(const AppWidgets *app) {
    guint64 process_ram = get_process_ram_usage_bytes();

    if (app->has_file_size && app->has_available_ram && process_ram > 0) {
        gchar *file_size = g_format_size((guint64)app->current_file_size_bytes);
        gchar *used_ram = g_format_size(process_ram);
        gchar *available_ram = g_format_size(app->available_ram_bytes);
        gchar *message = g_strdup_printf(
            "Loaded %zu lines from a %s file. App RAM: %s. Available RAM: %s. Click Load More to continue.",
            app->loaded_line_count,
            file_size,
            used_ram,
            available_ram
        );

        g_free(available_ram);
        g_free(used_ram);
        g_free(file_size);
        return message;
    }

    if (app->has_file_size && app->has_available_ram) {
        gchar *file_size = g_format_size((guint64)app->current_file_size_bytes);
        gchar *available_ram = g_format_size(app->available_ram_bytes);
        gchar *message = g_strdup_printf(
            "Loaded %zu lines from a %s file. Available RAM: %s. Click Load More to continue.",
            app->loaded_line_count,
            file_size,
            available_ram
        );

        g_free(available_ram);
        g_free(file_size);
        return message;
    }

    if (app->has_file_size) {
        gchar *file_size = g_format_size((guint64)app->current_file_size_bytes);
        gchar *message = g_strdup_printf(
            "Loaded %zu lines from a %s file. Click Load More to continue.",
            app->loaded_line_count,
            file_size
        );

        g_free(file_size);
        return message;
    }

    return g_strdup_printf(
        "Loaded %zu lines. Click Load More to continue.",
        app->loaded_line_count
    );
}

static gchar *build_complete_load_status(const AppWidgets *app) {
    guint64 process_ram = get_process_ram_usage_bytes();

    if (app->has_file_size && process_ram > 0) {
        gchar *file_size = g_format_size((guint64)app->current_file_size_bytes);
        gchar *used_ram = g_format_size(process_ram);
        gchar *message = g_strdup_printf(
            "Loaded entire file (%zu lines, %s). App RAM: %s.",
            app->loaded_line_count,
            file_size,
            used_ram
        );

        g_free(used_ram);
        g_free(file_size);
        return message;
    }

    if (app->has_file_size) {
        gchar *file_size = g_format_size((guint64)app->current_file_size_bytes);
        gchar *message = g_strdup_printf(
            "Loaded entire file (%zu lines, %s).",
            app->loaded_line_count,
            file_size
        );

        g_free(file_size);
        return message;
    }

    return g_strdup_printf(
        "Loaded entire file (%zu lines).",
        app->loaded_line_count
    );
}

static void replace_buffer_contents(AppWidgets *app, const gchar *contents, gint length) {
    gsize content_length = length >= 0 ? (gsize)length : strlen(contents);

    app->ignore_buffer_changes = TRUE;
    gtk_text_buffer_set_text(app->buffer, contents, length);
    app->ignore_buffer_changes = FALSE;
    set_rendered_text_cache(app, contents, content_length);
    set_modified(app, FALSE);
}

static void append_buffer_contents(AppWidgets *app, const gchar *contents, gint length) {
    gboolean was_modified = app->is_modified;
    GtkTextIter end;

    app->ignore_buffer_changes = TRUE;
    gtk_text_buffer_get_end_iter(app->buffer, &end);
    gtk_text_buffer_insert(app->buffer, &end, contents, length);
    app->ignore_buffer_changes = FALSE;
    append_rendered_text_cache(app, contents, (gsize)length);
    set_modified(app, was_modified);
}

static gboolean ensure_full_file_loaded(AppWidgets *app) {
    while (app->lazy_stream != NULL) {
        if (!load_next_chunk(app, FALSE)) {
            return FALSE;
        }
    }

    return TRUE;
}

void free_app_widgets(gpointer data) {
    AppWidgets *app = data;

    /* Cancel any live async operations before syncing state. */
    if (app->highlight_idle_id) {
        g_source_remove(app->highlight_idle_id);
        app->highlight_idle_id = 0;
    }
    autocorrect_cancel_pending(app);

    /* Save current tab's live state and free all tab document resources. */
    tabs_cleanup(app);

    /* tabs_cleanup nulls the convenience pointers, so nothing below double-frees. */
    features_free(app);

    g_free(app);
}

void set_status(AppWidgets *app, const char *message) {
    gtk_label_set_text(app->status_label, message);
}

void set_load_more_available(AppWidgets *app, gboolean available) {
    if (app->load_more_button != NULL) {
        gtk_widget_set_sensitive(app->load_more_button, available);
    }
}

void clear_lazy_loader(AppWidgets *app) {
    if (app->lazy_stream != NULL) {
        g_object_unref(app->lazy_stream);
        app->lazy_stream = NULL;
    }

    set_load_more_available(app, FALSE);
}

gchar *get_document_name(AppWidgets *app) {
    gchar *file_name = NULL;

    if (app->current_file != NULL) {
        file_name = g_file_get_basename(app->current_file);
    }

    if (file_name == NULL) {
        file_name = g_strdup("Untitled");
    }

    return file_name;
}

void update_window_title(AppWidgets *app) {
    gchar *file_name    = get_document_name(app);
    gchar *display_name = app->is_modified
                          ? g_strdup_printf("%s *", file_name)
                          : g_strdup(file_name);
    gchar *title        = g_strdup_printf("%s - Custom Text Editor", display_name);

    gtk_window_set_title(app->window, title);
    gtk_label_set_text(app->file_label, display_name);

    /* Keep the active tab's header label in sync. */
    tab_update_label(app);

    g_free(title);
    g_free(display_name);
    g_free(file_name);
}

void set_current_file_path(AppWidgets *app, const gchar *path) {
    GFile *file = NULL;

    if (path != NULL && path[0] != '\0') {
        file = g_file_new_for_path(path);
    }

    set_current_file(app, file);

    if (file != NULL) {
        g_object_unref(file);
    }
}

void set_current_file(AppWidgets *app, GFile *file) {
    GFile *new_file = NULL;

    if (file != NULL) {
        new_file = g_object_ref(file);
    }

    if (app->current_file != NULL) {
        g_object_unref(app->current_file);
    }

    app->current_file = new_file;
    update_window_title(app);
}

void set_modified(AppWidgets *app, gboolean modified) {
    if (app->is_modified == modified) {
        return;
    }

    app->is_modified = modified;
    update_window_title(app);
}

void create_new_document(AppWidgets *app) {
    clear_lazy_loader(app);
    clear_system_info(app);
    piece_table_clear(app->piece_table);
    history_clear(app->history);
    app->loaded_line_count = 0;
    replace_buffer_contents(app, "", 0);
    set_current_file(app, NULL);
    app->highlight_lang = 0;
    highlight_clear(app);
    set_status(app, "New file.");
}

void close_application(AppWidgets *app) {
    app->allow_window_close = TRUE;
    gtk_window_destroy(app->window);
}

void load_file_into_buffer_path(AppWidgets *app, const gchar *path) {
    GFile *file;

    if (path == NULL || path[0] == '\0') {
        return;
    }

    file = g_file_new_for_path(path);
    load_file_into_buffer(app, file);
    g_object_unref(file);
}

void load_file_into_buffer(AppWidgets *app, GFile *file) {
    GFileInputStream *file_stream = NULL;
    GDataInputStream *lazy_stream = NULL;
    GError *error = NULL;

    file_stream = g_file_read(file, NULL, &error);

    if (file_stream == NULL) {
        set_status(app, error->message);
        g_clear_error(&error);
        return;
    }

    lazy_stream = g_data_input_stream_new(G_INPUT_STREAM(file_stream));
    g_data_input_stream_set_newline_type(lazy_stream, G_DATA_STREAM_NEWLINE_TYPE_ANY);
    g_object_unref(file_stream);

    clear_lazy_loader(app);
    update_system_info_for_file(app, file);
    piece_table_clear(app->piece_table);
    history_clear(app->history);
    app->lazy_stream = lazy_stream;
    app->loaded_line_count = 0;
    highlight_cancel(app);
    highlight_clear(app);
    replace_buffer_contents(app, "", 0);
    set_current_file(app, file);
    load_next_chunk(app, TRUE);

    gchar *fpath = g_file_get_path(file);
    if (fpath != NULL) {
        add_recent_file(app, fpath);
        g_free(fpath);
    }

    highlight_detect_language(app);
    highlight_schedule(app);
}

gboolean save_buffer_to_file(AppWidgets *app, GFile *file) {
    gchar *contents = NULL;
    GError *error = NULL;

    if (!ensure_full_file_loaded(app)) {
        return FALSE;
    }

    contents = piece_table_build_text(app->piece_table);

    if (!g_file_replace_contents(file, contents, strlen(contents), NULL, FALSE, G_FILE_CREATE_NONE, NULL, NULL, &error)) {
        set_status(app, error->message);
        g_clear_error(&error);
        g_free(contents);
        return FALSE;
    }

    set_current_file(app, file);
    set_modified(app, FALSE);
    set_status(app, "File saved.");

    g_free(contents);
    return TRUE;
}

gboolean save_buffer_to_file_path(AppWidgets *app, const gchar *path) {
    GFile *file;
    gboolean saved;

    if (path == NULL || path[0] == '\0') {
        return FALSE;
    }

    file = g_file_new_for_path(path);
    saved = save_buffer_to_file(app, file);
    g_object_unref(file);
    return saved;
}

gboolean load_next_chunk(AppWidgets *app, gboolean update_status) {
    GString *chunk = NULL;
    GError *error = NULL;
    gsize chunk_line_count = 0;
    gboolean reached_end = FALSE;

    if (app->lazy_stream == NULL) {
        if (update_status) {
            set_status(app, "Nothing more to load.");
        }
        set_load_more_available(app, FALSE);
        return TRUE;
    }

    chunk = g_string_new(NULL);

    while (chunk_line_count < LAZY_LOAD_LINES_PER_CHUNK) {
        gsize length = 0;
        gchar *line = g_data_input_stream_read_line_utf8(app->lazy_stream, &length, NULL, &error);

        if (line == NULL) {
            reached_end = error == NULL;
            break;
        }

        g_string_append_len(chunk, line, length);
        g_string_append_c(chunk, '\n');
        g_free(line);
        chunk_line_count++;
    }

    if (error != NULL) {
        set_status(app, error->message);
        g_clear_error(&error);
        g_string_free(chunk, TRUE);
        clear_lazy_loader(app);
        return FALSE;
    }

    if (chunk->len > 0) {
        piece_table_append_original(app->piece_table, chunk->str, chunk->len);
    }

    if (app->loaded_line_count == 0) {
        replace_buffer_contents(app, chunk->str, (gint)chunk->len);
    } else if (chunk->len > 0) {
        append_buffer_contents(app, chunk->str, (gint)chunk->len);
    }

    app->loaded_line_count += chunk_line_count;

    if (reached_end || chunk_line_count == 0) {
        clear_lazy_loader(app);
    } else {
        set_load_more_available(app, TRUE);
    }

    if (update_status) {
        if (app->loaded_line_count == 0) {
            set_status(app, "File loaded.");
        } else if (app->lazy_stream != NULL) {
            gchar *message = build_partial_load_status(app);
            set_status(app, message);
            g_free(message);
        } else {
            gchar *message = build_complete_load_status(app);
            set_status(app, message);
            g_free(message);
        }
    }

    g_string_free(chunk, TRUE);
    return TRUE;
}

void sync_piece_table_with_buffer(AppWidgets *app) {
    GtkTextIter start;
    GtkTextIter end;
    gchar *new_text = NULL;
    const gchar *old_text = NULL;
    const gchar *old_prefix_end = NULL;
    const gchar *new_prefix_end = NULL;
    const gchar *old_end = NULL;
    const gchar *new_end = NULL;
    gsize prefix_bytes = 0;
    gsize old_delete_length = 0;
    gsize new_insert_length = 0;

    gtk_text_buffer_get_bounds(app->buffer, &start, &end);
    new_text = gtk_text_buffer_get_text(app->buffer, &start, &end, FALSE);
    old_text = app->rendered_text_cache != NULL ? app->rendered_text_cache->str : "";

    old_prefix_end = old_text;
    new_prefix_end = new_text;

    while (*old_prefix_end != '\0' && *new_prefix_end != '\0') {
        if (g_utf8_get_char(old_prefix_end) != g_utf8_get_char(new_prefix_end)) {
            break;
        }

        old_prefix_end = g_utf8_next_char(old_prefix_end);
        new_prefix_end = g_utf8_next_char(new_prefix_end);
    }

    old_end = old_text + strlen(old_text);
    new_end = new_text + strlen(new_text);

    while (old_end > old_prefix_end && new_end > new_prefix_end) {
        const gchar *old_prev = g_utf8_find_prev_char(old_text, old_end);
        const gchar *new_prev = g_utf8_find_prev_char(new_text, new_end);

        if (old_prev == NULL || new_prev == NULL) {
            break;
        }

        if (g_utf8_get_char(old_prev) != g_utf8_get_char(new_prev)) {
            break;
        }

        old_end = old_prev;
        new_end = new_prev;
    }

    prefix_bytes = (gsize)(old_prefix_end - old_text);
    old_delete_length = (gsize)(old_end - old_prefix_end);
    new_insert_length = (gsize)(new_end - new_prefix_end);

    if (!app->ignore_history && (old_delete_length > 0 || new_insert_length > 0)) {
        history_push(app->history,
                     prefix_bytes,
                     old_prefix_end, old_delete_length,
                     new_prefix_end, new_insert_length);
    }

    if (old_delete_length > 0) {
        piece_table_delete(app->piece_table, prefix_bytes, old_delete_length);
    }

    if (new_insert_length > 0) {
        piece_table_insert(app->piece_table, prefix_bytes, new_prefix_end, new_insert_length);
    }

    set_rendered_text_cache(app, new_text, strlen(new_text));
    g_free(new_text);
}

static void apply_edit_to_buffer(AppWidgets *app, gsize offset,
                                 const gchar *insert_text, gsize insert_length,
                                 gsize delete_length) {
    gchar *rebuilt = NULL;
    gsize rebuilt_len = 0;
    GtkTextIter cursor_iter;
    glong cursor_char = 0;

    if (delete_length > 0) {
        piece_table_delete(app->piece_table, offset, delete_length);
    }

    if (insert_length > 0) {
        piece_table_insert(app->piece_table, offset, insert_text, insert_length);
    }

    rebuilt = piece_table_build_text(app->piece_table);
    rebuilt_len = strlen(rebuilt);

    app->ignore_buffer_changes = TRUE;
    gtk_text_buffer_set_text(app->buffer, rebuilt, (gint)rebuilt_len);
    app->ignore_buffer_changes = FALSE;

    cursor_char = (glong)g_utf8_pointer_to_offset(rebuilt,
        rebuilt + MIN(offset + insert_length, rebuilt_len));
    gtk_text_buffer_get_iter_at_offset(app->buffer, &cursor_iter, (gint)cursor_char);
    gtk_text_buffer_place_cursor(app->buffer, &cursor_iter);

    set_rendered_text_cache(app, rebuilt, rebuilt_len);
    g_free(rebuilt);
}

void perform_undo(AppWidgets *app) {
    EditRecord *record = NULL;

    if (!history_can_undo(app->history)) {
        set_status(app, "Nothing to undo.");
        return;
    }

    record = history_pop_undo(app->history);

    if (record == NULL) {
        return;
    }

    app->ignore_history = TRUE;

    apply_edit_to_buffer(app,
                         record->offset,
                         record->deleted_text, record->deleted_length,
                         record->inserted_length);

    app->ignore_history = FALSE;

    set_modified(app, TRUE);
    set_status(app, "Undone.");
    edit_record_free(record);
}

void perform_redo(AppWidgets *app) {
    EditRecord *record = NULL;

    if (!history_can_redo(app->history)) {
        set_status(app, "Nothing to redo.");
        return;
    }

    record = history_pop_redo(app->history);

    if (record == NULL) {
        return;
    }

    app->ignore_history = TRUE;

    apply_edit_to_buffer(app,
                         record->offset,
                         record->inserted_text, record->inserted_length,
                         record->deleted_length);

    app->ignore_history = FALSE;

    set_modified(app, TRUE);
    set_status(app, "Redone.");
    edit_record_free(record);
}
