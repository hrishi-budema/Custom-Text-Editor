#include "app.h"
#include "system_info.h"

#include <string.h>

static gchar *build_partial_load_status(const AppWidgets *app) {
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
    app->ignore_buffer_changes = TRUE;
    gtk_text_buffer_set_text(app->buffer, contents, length);
    app->ignore_buffer_changes = FALSE;
    set_modified(app, FALSE);
}

static void append_buffer_contents(AppWidgets *app, const gchar *contents, gint length) {
    gboolean was_modified = app->is_modified;
    GtkTextIter end;

    app->ignore_buffer_changes = TRUE;
    gtk_text_buffer_get_end_iter(app->buffer, &end);
    gtk_text_buffer_insert(app->buffer, &end, contents, length);
    app->ignore_buffer_changes = FALSE;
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

    if (app->lazy_stream != NULL) {
        g_object_unref(app->lazy_stream);
    }

    if (app->current_file != NULL) {
        g_object_unref(app->current_file);
    }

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
    gchar *file_name = get_document_name(app);
    gchar *display_name = NULL;
    gchar *title = NULL;

    if (app->is_modified) {
        display_name = g_strdup_printf("%s *", file_name);
    } else {
        display_name = g_strdup(file_name);
    }

    title = g_strdup_printf("%s - Custom Text Editor", display_name);
    gtk_window_set_title(app->window, title);
    gtk_label_set_text(app->file_label, display_name);

    g_free(title);
    g_free(display_name);
    g_free(file_name);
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
    app->loaded_line_count = 0;
    replace_buffer_contents(app, "", 0);
    set_current_file(app, NULL);
    set_status(app, "New file.");
}

void close_application(AppWidgets *app) {
    app->allow_window_close = TRUE;
    gtk_window_destroy(app->window);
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
    app->lazy_stream = lazy_stream;
    app->loaded_line_count = 0;
    replace_buffer_contents(app, "", 0);
    set_current_file(app, file);
    load_next_chunk(app, TRUE);
}

gboolean save_buffer_to_file(AppWidgets *app, GFile *file) {
    GtkTextIter start;
    GtkTextIter end;
    gchar *contents = NULL;
    GError *error = NULL;

    if (!ensure_full_file_loaded(app)) {
        return FALSE;
    }

    gtk_text_buffer_get_bounds(app->buffer, &start, &end);
    contents = gtk_text_buffer_get_text(app->buffer, &start, &end, FALSE);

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
