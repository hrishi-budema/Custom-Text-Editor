#include "app.h"
#include "autocorrect.h"
#include "features.h"
#include "highlight.h"
#include "history.h"
#include "piece_table.h"
#include "system_info.h"
#include "tabs.h"

#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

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

static gdouble estimate_next_load_seconds(const AppWidgets *app) {
    if (app->lazy_stream == NULL || app->loaded_line_count == 0 ||
        app->lazy_load_measured_seconds <= 0.0 ||
        app->lazy_load_lines_per_chunk == 0) {
        return -1.0;
    }

    return (app->lazy_load_measured_seconds / (gdouble)app->loaded_line_count) *
           (gdouble)app->lazy_load_lines_per_chunk;
}

static gchar *format_duration(gdouble seconds) {
    seconds = MAX(seconds, 0.01);

    if (seconds < 1.0) {
        return g_strdup_printf("%.2f s", seconds);
    }

    if (seconds < 10.0) {
        return g_strdup_printf("%.1f s", seconds);
    }

    if (seconds < 60.0) {
        return g_strdup_printf("%.0f s", seconds);
    }

    guint rounded_seconds = (guint)(seconds + 0.5);
    return g_strdup_printf("%um %02us",
                           rounded_seconds / 60,
                           rounded_seconds % 60);
}

static gchar *build_next_load_hint(const AppWidgets *app) {
    if (app->lazy_stream == NULL) {
        return g_strdup("All lines for this file are already loaded.");
    }

    gdouble seconds = estimate_next_load_seconds(app);

    if (seconds <= 0.0) {
        return g_strdup_printf("Next %zu lines: measuring...",
                               app->lazy_load_lines_per_chunk);
    }

    gchar *duration = format_duration(seconds);
    gchar *message = g_strdup_printf("Next %zu lines: about %s.",
                                     app->lazy_load_lines_per_chunk,
                                     duration);
    g_free(duration);
    return message;
}

static void update_load_more_controls(AppWidgets *app, gboolean available) {
    if (app->load_more_button != NULL) {
        if (available) {
            gchar *label = NULL;
            gchar *tooltip = NULL;
            gdouble seconds = estimate_next_load_seconds(app);

            if (seconds > 0.0) {
                gchar *duration = format_duration(seconds);
                label = g_strdup_printf("Load %zu More (%s)",
                                        app->lazy_load_lines_per_chunk,
                                        duration);
                tooltip = g_strdup_printf(
                    "Load the next %zu lines. Estimated time: %s.",
                    app->lazy_load_lines_per_chunk,
                    duration
                );
                g_free(duration);
            } else {
                label = g_strdup_printf("Load %zu More",
                                        app->lazy_load_lines_per_chunk);
                tooltip = g_strdup_printf(
                    "Load the next %zu lines. The current file is still being measured.",
                    app->lazy_load_lines_per_chunk
                );
            }

            gtk_button_set_label(GTK_BUTTON(app->load_more_button), label);
            gtk_widget_set_tooltip_text(app->load_more_button, tooltip);
            g_free(tooltip);
            g_free(label);
        } else {
            gtk_button_set_label(GTK_BUTTON(app->load_more_button), "Load More");
            gtk_widget_set_tooltip_text(
                app->load_more_button,
                app->loaded_line_count > 0
                ? "All available lines are already loaded."
                : "Open a large file to use Load More."
            );
        }

        gtk_widget_set_sensitive(app->load_more_button, available);
    }

    if (app->load_more_eta_label != NULL) {
        gchar *hint = available
                      ? build_next_load_hint(app)
                      : (app->loaded_line_count > 0
                         ? g_strdup("All lines for this file are already loaded.")
                         : g_strdup("Open a large file to estimate the next load time."));
        gtk_label_set_text(app->load_more_eta_label, hint);
        g_free(hint);
    }
}

static gchar *build_partial_load_status(const AppWidgets *app) {
    guint64 process_ram = get_process_ram_usage_bytes();
    gchar *next_load_hint = build_next_load_hint(app);

    if (app->has_file_size && app->has_available_ram && process_ram > 0) {
        gchar *file_size = g_format_size((guint64)app->current_file_size_bytes);
        gchar *used_ram = g_format_size(process_ram);
        gchar *available_ram = g_format_size(app->available_ram_bytes);
        gchar *message = g_strdup_printf(
            "Loaded %zu lines from a %s file. App RAM: %s. Available RAM: %s. %s",
            app->loaded_line_count,
            file_size,
            used_ram,
            available_ram,
            next_load_hint
        );

        g_free(available_ram);
        g_free(used_ram);
        g_free(file_size);
        g_free(next_load_hint);
        return message;
    }

    if (app->has_file_size && app->has_available_ram) {
        gchar *file_size = g_format_size((guint64)app->current_file_size_bytes);
        gchar *available_ram = g_format_size(app->available_ram_bytes);
        gchar *message = g_strdup_printf(
            "Loaded %zu lines from a %s file. Available RAM: %s. %s",
            app->loaded_line_count,
            file_size,
            available_ram,
            next_load_hint
        );

        g_free(available_ram);
        g_free(file_size);
        g_free(next_load_hint);
        return message;
    }

    if (app->has_file_size) {
        gchar *file_size = g_format_size((guint64)app->current_file_size_bytes);
        gchar *message = g_strdup_printf(
            "Loaded %zu lines from a %s file. %s",
            app->loaded_line_count,
            file_size,
            next_load_hint
        );

        g_free(file_size);
        g_free(next_load_hint);
        return message;
    }

    gchar *message = g_strdup_printf(
        "Loaded %zu lines. %s",
        app->loaded_line_count,
        next_load_hint
    );
    g_free(next_load_hint);
    return message;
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
    update_load_more_controls(app, available);
}

void set_lazy_load_lines_per_chunk(AppWidgets *app, gsize lines) {
    gsize clamped_lines = CLAMP(lines,
                                (gsize)MIN_LAZY_LOAD_LINES_PER_CHUNK,
                                (gsize)MAX_LAZY_LOAD_LINES_PER_CHUNK);

    if (app->lazy_load_lines_per_chunk == clamped_lines) {
        set_load_more_available(app, app->lazy_stream != NULL);
        return;
    }

    app->lazy_load_lines_per_chunk = clamped_lines;
    set_load_more_available(app, app->lazy_stream != NULL);

    gchar *message = NULL;

    if (app->lazy_stream != NULL && app->loaded_line_count > 0) {
        message = build_partial_load_status(app);
    } else {
        message = g_strdup_printf("Load More now loads %zu lines at a time.",
                                  clamped_lines);
    }

    set_status(app, message);
    g_free(message);
}

void clear_lazy_loader(AppWidgets *app) {
    if (app->lazy_stream != NULL) {
        fclose(app->lazy_stream);
        app->lazy_stream = NULL;
    }

    set_load_more_available(app, FALSE);
}

gchar *get_document_name(AppWidgets *app) {
    gchar *file_name = NULL;

    if (app->current_file != NULL) {
        file_name = g_path_get_basename(app->current_file);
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

/* Copy path first, then free the old pointer — avoids use-after-free when
   path == app->current_file (e.g. Ctrl+S passes app->current_file directly). */
void set_current_file_path(AppWidgets *app, const gchar *path) {
    gchar *new_path = (path != NULL && path[0] != '\0') ? g_strdup(path) : NULL;
    g_free(app->current_file);
    app->current_file = new_path;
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
    app->lazy_load_measured_seconds = 0.0;
    replace_buffer_contents(app, "", 0);
    set_current_file_path(app, NULL);
    app->highlight_lang = 0;
    highlight_clear(app);
    set_status(app, "New file.");
}

void close_application(AppWidgets *app) {
    app->allow_window_close = TRUE;
    gtk_window_destroy(app->window);
}

void load_file_into_buffer_path(AppWidgets *app, const gchar *path) {
    FILE *stream;
    int fd;

    if (path == NULL || path[0] == '\0') {
        return;
    }

    fd = open(path, O_RDONLY);
    if (fd < 0) {
        set_status(app, g_strerror(errno));
        return;
    }

    stream = fdopen(fd, "r");
    if (stream == NULL) {
        close(fd);
        set_status(app, g_strerror(errno));
        return;
    }

    clear_lazy_loader(app);
    update_system_info_for_path(app, path);
    piece_table_clear(app->piece_table);
    history_clear(app->history);
    app->lazy_stream = stream;
    app->loaded_line_count = 0;
    app->lazy_load_measured_seconds = 0.0;
    highlight_cancel(app);
    highlight_clear(app);
    replace_buffer_contents(app, "", 0);
    set_current_file_path(app, path);
    load_next_chunk(app, TRUE);
    add_recent_file(app, path);

    highlight_detect_language(app);
    highlight_schedule(app);
}

gboolean save_buffer_to_file_path(AppWidgets *app, const gchar *path) {
    gchar *contents = NULL;
    const gchar *data;
    gsize remaining;
    int fd;

    if (path == NULL || path[0] == '\0' || !ensure_full_file_loaded(app)) {
        return FALSE;
    }

    contents = piece_table_build_text(app->piece_table);
    fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        set_status(app, g_strerror(errno));
        g_free(contents);
        return FALSE;
    }

    data = contents;
    remaining = strlen(contents);

    while (remaining > 0) {
        ssize_t written = write(fd, data, remaining);

        if (written <= 0) {
            close(fd);
            set_status(app, written < 0 ? g_strerror(errno) : "File save failed.");
            g_free(contents);
            return FALSE;
        }

        data += written;
        remaining -= (gsize)written;
    }

    close(fd);

    set_current_file_path(app, path);
    set_modified(app, FALSE);
    set_status(app, "File saved.");
    g_free(contents);
    return TRUE;
}

gboolean load_next_chunk(AppWidgets *app, gboolean update_status) {
    GString *chunk = NULL;
    gsize chunk_line_count = 0;
    gboolean reached_end = FALSE;
    char *line = NULL;
    size_t capacity = 0;
    gint64 started_at = 0;

    if (app->lazy_stream == NULL) {
        if (update_status) {
            set_status(app, "Nothing more to load.");
        }
        set_load_more_available(app, FALSE);
        return TRUE;
    }

    chunk = g_string_new(NULL);
    started_at = g_get_monotonic_time();

    while (chunk_line_count < app->lazy_load_lines_per_chunk) {
        ssize_t length = getline(&line, &capacity, app->lazy_stream);

        if (length < 0) {
            reached_end = TRUE;
            break;
        }

        g_string_append_len(chunk, line, length);
        chunk_line_count++;
    }
    g_free(line);

    if (chunk->len > 0) {
        piece_table_append_original(app->piece_table, chunk->str, chunk->len);
    }

    if (app->loaded_line_count == 0) {
        replace_buffer_contents(app, chunk->str, (gint)chunk->len);
    } else if (chunk->len > 0) {
        append_buffer_contents(app, chunk->str, (gint)chunk->len);
    }

    app->loaded_line_count += chunk_line_count;

    if (chunk_line_count > 0) {
        gdouble elapsed_seconds =
            (gdouble)(g_get_monotonic_time() - started_at) / G_USEC_PER_SEC;
        app->lazy_load_measured_seconds += elapsed_seconds;
    }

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
