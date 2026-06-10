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

typedef struct {
    GtkWindow *window;
    GtkLabel  *detail_label;
    GtkWidget *cancel_button;
    gboolean   cancelled;
    guint      cancel_timeout_id;
} SlowLoadDialog;

typedef struct {
    gsize target_line;
} EnsureLineLoadContext;

enum {
    MIN_VIRTUAL_WINDOW_LINES = 200,
    MIN_VIRTUAL_WINDOW_OVERLAP = 40,
    MAX_VIRTUAL_WINDOW_PRE_CONTEXT = 20,
    LINE_INDEX_PROGRESS_INTERVAL = 512
};

static gboolean load_next_chunk_internal(AppWidgets *app,
                                         gboolean update_status,
                                         SlowLoadDialog *dialog,
                                         gboolean *cancelled);
static void replace_buffer_contents(AppWidgets *app, const gchar *contents, gint length);
static void clear_line_index(AppWidgets *app);
static void leave_virtual_window_mode(AppWidgets *app);
static gboolean ensure_line_index_for_line(AppWidgets *app,
                                           gsize target_line,
                                           const gchar *operation,
                                           gboolean *cancelled);
static gboolean load_virtual_window(AppWidgets *app,
                                    gsize start_line,
                                    gsize focus_line,
                                    const gchar *operation,
                                    gboolean *cancelled);

static void pump_pending_events(void) {
    GMainContext *context = g_main_context_default();

    while (g_main_context_pending(context)) {
        g_main_context_iteration(context, FALSE);
    }
}

static void refresh_loaded_buffer_ui(AppWidgets *app) {
    update_stats(app);
    update_current_line_highlight(app);
    highlight_schedule(app);

    if (app->line_number_area != NULL) {
        gtk_widget_queue_draw(app->line_number_area);
    }
}

static gboolean on_slow_load_close_request(GtkWindow *window, gpointer user_data) {
    (void)window;
    SlowLoadDialog *dialog = user_data;
    dialog->cancelled = TRUE;
    return TRUE;
}

static void on_slow_load_cancel_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    SlowLoadDialog *dialog = user_data;
    dialog->cancelled = TRUE;
}

static gboolean enable_slow_load_cancel(gpointer user_data) {
    SlowLoadDialog *dialog = user_data;
    dialog->cancel_timeout_id = 0;
    gtk_widget_set_visible(dialog->cancel_button, TRUE);
    gtk_label_set_text(dialog->detail_label,
                       "Still loading. You can stop this operation.");
    return G_SOURCE_REMOVE;
}

static SlowLoadDialog *slow_load_dialog_new(AppWidgets *app, const gchar *operation) {
    GtkWidget *dialog_widget = gtk_window_new();
    GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    GtkWidget *spinner = gtk_spinner_new();
    GtkWidget *title_label = gtk_label_new(operation != NULL ? operation : "Loading...");
    GtkWidget *detail_label = gtk_label_new("Loading...");
    GtkWidget *cancel_button = gtk_button_new_with_label("Stop");
    SlowLoadDialog *dialog = g_new0(SlowLoadDialog, 1);

    gtk_window_set_title(GTK_WINDOW(dialog_widget), "Loading");
    gtk_window_set_transient_for(GTK_WINDOW(dialog_widget), app->window);
    gtk_window_set_modal(GTK_WINDOW(dialog_widget), TRUE);
    gtk_window_set_default_size(GTK_WINDOW(dialog_widget), 320, -1);
    gtk_window_set_resizable(GTK_WINDOW(dialog_widget), FALSE);

    gtk_widget_set_margin_top(outer, 16);
    gtk_widget_set_margin_bottom(outer, 16);
    gtk_widget_set_margin_start(outer, 16);
    gtk_widget_set_margin_end(outer, 16);

    gtk_widget_set_halign(spinner, GTK_ALIGN_CENTER);
    gtk_spinner_start(GTK_SPINNER(spinner));

    gtk_label_set_wrap(GTK_LABEL(title_label), TRUE);
    gtk_label_set_xalign(GTK_LABEL(title_label), 0.0f);
    gtk_label_set_wrap(GTK_LABEL(detail_label), TRUE);
    gtk_label_set_xalign(GTK_LABEL(detail_label), 0.0f);
    gtk_widget_set_visible(cancel_button, FALSE);
    gtk_widget_set_halign(cancel_button, GTK_ALIGN_END);

    gtk_box_append(GTK_BOX(outer), spinner);
    gtk_box_append(GTK_BOX(outer), title_label);
    gtk_box_append(GTK_BOX(outer), detail_label);
    gtk_box_append(GTK_BOX(outer), cancel_button);
    gtk_window_set_child(GTK_WINDOW(dialog_widget), outer);

    dialog->window = GTK_WINDOW(dialog_widget);
    dialog->detail_label = GTK_LABEL(detail_label);
    dialog->cancel_button = cancel_button;
    dialog->cancel_timeout_id = g_timeout_add(20000, enable_slow_load_cancel, dialog);

    g_signal_connect(dialog_widget, "close-request",
                     G_CALLBACK(on_slow_load_close_request), dialog);
    g_signal_connect(cancel_button, "clicked",
                     G_CALLBACK(on_slow_load_cancel_clicked), dialog);

    gtk_window_present(GTK_WINDOW(dialog_widget));
    pump_pending_events();

    return dialog;
}

static void slow_load_dialog_update(SlowLoadDialog *dialog, gsize loaded_lines) {
    gchar *detail = g_strdup_printf("Loaded %zu lines so far.", loaded_lines);
    gtk_label_set_text(dialog->detail_label, detail);
    g_free(detail);
}

static void slow_load_dialog_free(SlowLoadDialog *dialog) {
    if (dialog == NULL) {
        return;
    }

    if (dialog->cancel_timeout_id != 0) {
        g_source_remove(dialog->cancel_timeout_id);
    }

    gtk_window_destroy(dialog->window);
    g_free(dialog);
    pump_pending_events();
}

static gsize get_virtual_window_line_count(const AppWidgets *app) {
    return MAX(app->lazy_load_lines_per_chunk, (gsize)MIN_VIRTUAL_WINDOW_LINES);
}

static gsize get_virtual_window_overlap(const AppWidgets *app) {
    return MAX((gsize)MIN_VIRTUAL_WINDOW_OVERLAP,
               get_virtual_window_line_count(app) / 4);
}

static gsize get_virtual_window_pre_context(const AppWidgets *app) {
    gsize window_lines = get_virtual_window_line_count(app);
    return MIN((gsize)MAX_VIRTUAL_WINDOW_PRE_CONTEXT,
               window_lines > 0 ? window_lines - 1 : 0);
}

static void reset_text_view_vertical_scroll(AppWidgets *app) {
    GtkAdjustment *adjustment =
        gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(app->text_view));

    if (adjustment != NULL) {
        gtk_adjustment_set_value(adjustment, 0.0);
    }
}

static gboolean resume_virtual_scroll_loading_cb(gpointer user_data) {
    AppWidgets *app = user_data;
    app->virtual_scroll_resume_id = 0;
    app->suppress_virtual_scroll_loading = FALSE;
    return G_SOURCE_REMOVE;
}

static void reset_virtual_scroll_loading_state(AppWidgets *app) {
    if (app->virtual_scroll_resume_id != 0) {
        g_source_remove(app->virtual_scroll_resume_id);
        app->virtual_scroll_resume_id = 0;
    }

    app->suppress_virtual_scroll_loading = FALSE;
}

static void suspend_virtual_scroll_loading(AppWidgets *app) {
    if (app->virtual_scroll_resume_id != 0) {
        g_source_remove(app->virtual_scroll_resume_id);
    }

    app->suppress_virtual_scroll_loading = TRUE;
    app->virtual_scroll_resume_id =
        g_timeout_add(250, resume_virtual_scroll_loading_cb, app);
}

static gboolean can_use_virtual_window(const AppWidgets *app, gsize target_line) {
    gsize window_lines = get_virtual_window_line_count(app);

    return app->current_file != NULL &&
           !app->is_modified &&
           (app->virtual_window_active ||
            target_line > app->loaded_line_count + window_lines);
}

static void clear_line_index(AppWidgets *app) {
    if (app->line_index_offsets != NULL) {
        g_array_free(app->line_index_offsets, TRUE);
        app->line_index_offsets = NULL;
    }

    app->line_index_scan_offset = 0;
    app->line_index_complete = FALSE;
}

static void leave_virtual_window_mode(AppWidgets *app) {
    reset_virtual_scroll_loading_state(app);

    if (app->virtual_window_forced_read_only) {
        app->read_only = app->read_only_before_virtual_window;
        gtk_text_view_set_editable(GTK_TEXT_VIEW(app->text_view), !app->read_only);
        gtk_text_view_set_cursor_visible(GTK_TEXT_VIEW(app->text_view), !app->read_only);
    }

    app->virtual_window_active = FALSE;
    app->virtual_window_forced_read_only = FALSE;
    app->buffer_first_line_number = 1;
}

static gboolean ensure_line_index_for_line(AppWidgets *app,
                                           gsize target_line,
                                           const gchar *operation,
                                           gboolean *cancelled) {
    int fd = -1;
    FILE *stream = NULL;
    char *line = NULL;
    size_t capacity = 0;
    SlowLoadDialog *dialog = NULL;
    gboolean local_cancelled = FALSE;

    if (cancelled != NULL) {
        *cancelled = FALSE;
    }

    if (target_line == 0 || app->current_file == NULL) {
        return FALSE;
    }

    if (app->line_index_complete ||
        (app->line_index_offsets != NULL &&
         app->line_index_offsets->len >= target_line)) {
        return TRUE;
    }

    if (app->line_index_offsets == NULL) {
        app->line_index_offsets = g_array_new(FALSE, FALSE, sizeof(goffset));
    }

    fd = open(app->current_file, O_RDONLY);
    if (fd < 0) {
        set_status(app, g_strerror(errno));
        return FALSE;
    }

    if (lseek(fd, (off_t)app->line_index_scan_offset, SEEK_SET) < 0) {
        set_status(app, g_strerror(errno));
        close(fd);
        return FALSE;
    }

    stream = fdopen(fd, "r");
    if (stream == NULL) {
        set_status(app, g_strerror(errno));
        close(fd);
        return FALSE;
    }

    dialog = slow_load_dialog_new(app, operation);
    slow_load_dialog_update(dialog,
                            app->line_index_offsets != NULL
                            ? app->line_index_offsets->len
                            : 0);

    while (!app->line_index_complete && app->line_index_offsets->len < target_line) {
        goffset line_start = app->line_index_scan_offset;
        ssize_t length = getline(&line, &capacity, stream);

        if (length < 0) {
            app->line_index_complete = TRUE;
            break;
        }

        g_array_append_val(app->line_index_offsets, line_start);
        app->line_index_scan_offset += (goffset)length;

        if ((app->line_index_offsets->len % LINE_INDEX_PROGRESS_INTERVAL) == 0) {
            slow_load_dialog_update(dialog, app->line_index_offsets->len);
            pump_pending_events();

            if (dialog->cancelled) {
                local_cancelled = TRUE;
                break;
            }
        }
    }

    g_free(line);
    fclose(stream);
    slow_load_dialog_free(dialog);

    if (cancelled != NULL) {
        *cancelled = local_cancelled;
    }

    return !local_cancelled;
}

static gboolean load_virtual_window(AppWidgets *app,
                                    gsize start_line,
                                    gsize focus_line,
                                    const gchar *operation,
                                    gboolean *cancelled) {
    GString *chunk = NULL;
    gsize actual_line_count = 0;
    gsize window_lines = get_virtual_window_line_count(app);
    gsize available_lines = 0;
    int fd = -1;
    FILE *stream = NULL;
    char *line = NULL;
    size_t capacity = 0;
    gint local_focus_line = 0;

    if (cancelled != NULL) {
        *cancelled = FALSE;
    }

    if (!ensure_line_index_for_line(app, focus_line, operation, cancelled)) {
        return FALSE;
    }

    available_lines = app->line_index_offsets != NULL ? app->line_index_offsets->len : 0;

    if (available_lines == 0) {
        leave_virtual_window_mode(app);
        clear_lazy_loader(app);
        piece_table_clear(app->piece_table);
        history_clear(app->history);
        replace_buffer_contents(app, "", 0);
        app->loaded_line_count = 0;
        app->buffer_first_line_number = 1;
        refresh_loaded_buffer_ui(app);
        set_status(app, "File is empty.");
        return TRUE;
    }

    focus_line = CLAMP(focus_line, (gsize)1, available_lines);
    start_line = MAX((gsize)1, start_line);
    start_line = MIN(start_line, focus_line);

    fd = open(app->current_file, O_RDONLY);
    if (fd < 0) {
        set_status(app, g_strerror(errno));
        return FALSE;
    }

    if (lseek(fd,
              (off_t)g_array_index(app->line_index_offsets, goffset, start_line - 1),
              SEEK_SET) < 0) {
        set_status(app, g_strerror(errno));
        close(fd);
        return FALSE;
    }

    stream = fdopen(fd, "r");
    if (stream == NULL) {
        set_status(app, g_strerror(errno));
        close(fd);
        return FALSE;
    }

    chunk = g_string_new(NULL);

    while (actual_line_count < window_lines) {
        ssize_t length = getline(&line, &capacity, stream);

        if (length < 0) {
            break;
        }

        g_string_append_len(chunk, line, length);
        actual_line_count++;
    }

    g_free(line);
    fclose(stream);

    clear_lazy_loader(app);
    piece_table_clear(app->piece_table);
    history_clear(app->history);
    highlight_cancel(app);
    highlight_clear(app);

    if (chunk->len > 0) {
        piece_table_append_original(app->piece_table, chunk->str, chunk->len);
    }

    suspend_virtual_scroll_loading(app);
    replace_buffer_contents(app, chunk->str, (gint)chunk->len);
    reset_text_view_vertical_scroll(app);
    app->loaded_line_count = actual_line_count;
    app->buffer_first_line_number = start_line;
    app->virtual_window_active = TRUE;

    if (!app->virtual_window_forced_read_only) {
        app->read_only_before_virtual_window = app->read_only;
    }

    app->virtual_window_forced_read_only = TRUE;
    app->read_only = TRUE;
    gtk_text_view_set_editable(GTK_TEXT_VIEW(app->text_view), FALSE);
    gtk_text_view_set_cursor_visible(GTK_TEXT_VIEW(app->text_view), FALSE);
    set_load_more_available(app, FALSE);

    if (app->syntax_highlight && app->highlight_lang != HL_NONE) {
        highlight_schedule(app);
    }

    local_focus_line = (gint)CLAMP(focus_line - start_line, (gsize)0,
                                   actual_line_count > 0 ? actual_line_count - 1 : 0);

    if (actual_line_count > 0) {
        GtkTextIter iter;
        gdouble yalign;
        gtk_text_buffer_get_iter_at_line(app->buffer, &iter, local_focus_line);
        gtk_text_buffer_place_cursor(app->buffer, &iter);
        yalign = actual_line_count > 1
                 ? MIN(0.25,
                       (gdouble)get_virtual_window_pre_context(app) /
                       (gdouble)(actual_line_count - 1))
                 : 0.0;
        gtk_text_view_scroll_to_iter(GTK_TEXT_VIEW(app->text_view),
                                     &iter, 0.0, TRUE, 0.0, yalign);
    }

    refresh_loaded_buffer_ui(app);

    {
        gsize end_line = start_line + (actual_line_count > 0 ? actual_line_count - 1 : 0);
        gchar *message = g_strdup_printf(
            "Showing lines %zu-%zu around line %zu. Scroll to load nearby lines. Read-only in sparse view.",
            start_line,
            end_line,
            focus_line
        );
        set_status(app, message);
        g_free(message);
    }

    g_string_free(chunk, TRUE);
    return TRUE;
}

static gboolean stop_when_target_line_loaded(AppWidgets *app,
                                             gsize previous_loaded_line_count,
                                             gint previous_char_count,
                                             gpointer user_data) {
    (void)previous_loaded_line_count;
    (void)previous_char_count;
    EnsureLineLoadContext *context = user_data;
    return app->loaded_line_count >= context->target_line;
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
    app->has_search_match = FALSE;
    app->search_match_start_offset = -1;
    app->search_match_end_offset = -1;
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
    app->has_search_match = FALSE;
    app->search_match_start_offset = -1;
    app->search_match_end_offset = -1;
    append_rendered_text_cache(app, contents, (gsize)length);
    set_modified(app, was_modified);
}

static gboolean ensure_full_file_loaded(AppWidgets *app) {
    while (app->lazy_stream != NULL) {
        gboolean cancelled = FALSE;

        if (!load_next_chunk_internal(app, FALSE, NULL, &cancelled)) {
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
    reset_virtual_scroll_loading_state(app);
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
    reset_virtual_scroll_loading_state(app);
    leave_virtual_window_mode(app);
    clear_lazy_loader(app);
    clear_line_index(app);
    clear_system_info(app);
    piece_table_clear(app->piece_table);
    history_clear(app->history);
    app->loaded_line_count = 0;
    app->buffer_first_line_number = 1;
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

    reset_virtual_scroll_loading_state(app);
    leave_virtual_window_mode(app);
    clear_lazy_loader(app);
    clear_line_index(app);
    update_system_info_for_path(app, path);
    piece_table_clear(app->piece_table);
    history_clear(app->history);
    app->lazy_stream = stream;
    app->loaded_line_count = 0;
    app->buffer_first_line_number = 1;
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
    gboolean cancelled = FALSE;

    if (app->virtual_window_active &&
        !ensure_normal_file_view(app, TRUE,
                                 "Loading the full file before saving...",
                                 &cancelled)) {
        set_status(app, cancelled ? "Save canceled." : "Save failed.");
        return FALSE;
    }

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
    gboolean cancelled = FALSE;
    return load_next_chunk_internal(app, update_status, NULL, &cancelled);
}

gboolean load_chunks_with_progress(AppWidgets *app,
                                   const gchar *operation,
                                   LazyLoadChunkObserver observer,
                                   gpointer user_data,
                                   gboolean *cancelled) {
    SlowLoadDialog *dialog = NULL;
    gboolean observer_stopped = FALSE;
    gboolean local_cancelled = FALSE;

    if (cancelled != NULL) {
        *cancelled = FALSE;
    }

    if (app->lazy_stream == NULL) {
        return TRUE;
    }

    dialog = slow_load_dialog_new(app, operation);
    slow_load_dialog_update(dialog, app->loaded_line_count);

    while (app->lazy_stream != NULL) {
        gsize previous_loaded_lines = app->loaded_line_count;
        gint previous_char_count = gtk_text_buffer_get_char_count(app->buffer);

        if (!load_next_chunk_internal(app, FALSE, dialog, &local_cancelled)) {
            slow_load_dialog_free(dialog);
            if (cancelled != NULL) {
                *cancelled = local_cancelled;
            }
            return FALSE;
        }

        slow_load_dialog_update(dialog, app->loaded_line_count);
        pump_pending_events();

        if (observer != NULL &&
            observer(app, previous_loaded_lines, previous_char_count, user_data)) {
            observer_stopped = TRUE;
            local_cancelled = FALSE;
            break;
        }

        if (local_cancelled || app->loaded_line_count == previous_loaded_lines) {
            break;
        }
    }

    slow_load_dialog_free(dialog);

    if (cancelled != NULL) {
        *cancelled = local_cancelled;
    }

    return observer_stopped || !local_cancelled;
}

gboolean ensure_line_loaded(AppWidgets *app,
                            gsize target_line,
                            const gchar *operation,
                            gboolean *cancelled) {
    EnsureLineLoadContext context = { .target_line = MAX(target_line, (gsize)1) };

    if (cancelled != NULL) {
        *cancelled = FALSE;
    }

    if (app->loaded_line_count >= context.target_line || app->lazy_stream == NULL) {
        return TRUE;
    }

    return load_chunks_with_progress(app, operation,
                                     stop_when_target_line_loaded,
                                     &context, cancelled);
}

gboolean ensure_full_file_loaded_interactive(AppWidgets *app,
                                             const gchar *operation,
                                             gboolean *cancelled) {
    return load_chunks_with_progress(app, operation, NULL, NULL, cancelled);
}

gboolean goto_line_windowed(AppWidgets *app,
                            gsize target_line,
                            const gchar *operation,
                            gboolean *cancelled) {
    if (cancelled != NULL) {
        *cancelled = FALSE;
    }

    target_line = MAX(target_line, (gsize)1);

    if (app->virtual_window_active) {
        gsize current_start = app->buffer_first_line_number;
        gsize current_end = current_start +
                            (app->loaded_line_count > 0 ? app->loaded_line_count - 1 : 0);

        if (target_line >= current_start && target_line <= current_end) {
            GtkTextIter iter;
            gtk_text_buffer_get_iter_at_line(app->buffer, &iter,
                                             (gint)(target_line - current_start));
            gtk_text_buffer_place_cursor(app->buffer, &iter);
            suspend_virtual_scroll_loading(app);
            gtk_text_view_scroll_to_iter(GTK_TEXT_VIEW(app->text_view),
                                         &iter, 0.0, TRUE, 0.0, 0.15);
            gtk_widget_grab_focus(app->text_view);
            return TRUE;
        }
    }

    if (!can_use_virtual_window(app, target_line)) {
        return ensure_line_loaded(app, target_line, operation, cancelled);
    }

    {
        gsize pre_context = get_virtual_window_pre_context(app);
        gsize start_line =
            target_line > pre_context
            ? target_line - pre_context
            : 1;
        return load_virtual_window(app, start_line, target_line, operation, cancelled);
    }
}

gboolean ensure_normal_file_view(AppWidgets *app,
                                 gboolean load_entire_file,
                                 const gchar *operation,
                                 gboolean *cancelled) {
    gchar *path = NULL;

    if (cancelled != NULL) {
        *cancelled = FALSE;
    }

    if (!app->virtual_window_active) {
        return load_entire_file
               ? ensure_full_file_loaded_interactive(app, operation, cancelled)
               : TRUE;
    }

    if (app->current_file == NULL) {
        return !load_entire_file;
    }

    path = g_strdup(app->current_file);
    load_file_into_buffer_path(app, path);
    g_free(path);

    return load_entire_file
           ? ensure_full_file_loaded_interactive(app, operation, cancelled)
           : TRUE;
}

void maybe_shift_virtual_window_for_scroll(AppWidgets *app,
                                           GtkAdjustment *adjustment) {
    static gboolean shifting = FALSE;
    gboolean cancelled = FALSE;
    gsize overlap;
    gsize step;
    gsize current_start;
    gsize current_end;
    gdouble value;
    gdouble upper;
    gdouble page_size;

    if (shifting || app->suppress_virtual_scroll_loading ||
        !app->virtual_window_active || adjustment == NULL ||
        app->loaded_line_count == 0) {
        return;
    }

    overlap = MIN(get_virtual_window_overlap(app),
                  app->loaded_line_count > 0 ? app->loaded_line_count - 1 : 0);
    step = MAX((gsize)1, app->loaded_line_count - overlap);
    current_start = app->buffer_first_line_number;
    current_end = current_start + app->loaded_line_count - 1;
    value = gtk_adjustment_get_value(adjustment);
    upper = gtk_adjustment_get_upper(adjustment);
    page_size = gtk_adjustment_get_page_size(adjustment);

    shifting = TRUE;

    if (value <= 1.0 && current_start > 1) {
        gsize new_start = current_start > step ? current_start - step : 1;
        gsize focus_line = MIN(current_start + overlap, current_end);

        if (!load_virtual_window(app, new_start, focus_line,
                                 "Loading nearby lines...", &cancelled) &&
            cancelled) {
            set_status(app, "Sparse loading canceled.");
        }
    } else if (value + page_size >= upper - 1.0 &&
               (!app->line_index_complete ||
                current_end < app->line_index_offsets->len)) {
        gsize new_start = current_start + step;
        gsize focus_line = new_start + overlap;

        if (!load_virtual_window(app, new_start, focus_line,
                                 "Loading nearby lines...", &cancelled) &&
            cancelled) {
            set_status(app, "Sparse loading canceled.");
        }
    }

    shifting = FALSE;
}

static gboolean load_next_chunk_internal(AppWidgets *app,
                                         gboolean update_status,
                                         SlowLoadDialog *dialog,
                                         gboolean *cancelled) {
    GString *chunk = NULL;
    gsize chunk_line_count = 0;
    gboolean reached_end = FALSE;
    gboolean local_cancelled = FALSE;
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

        if (dialog != NULL && (chunk_line_count % 64) == 0) {
            slow_load_dialog_update(dialog, app->loaded_line_count + chunk_line_count);
            pump_pending_events();

            if (dialog->cancelled) {
                local_cancelled = TRUE;
                break;
            }
        }
    }
    g_free(line);

    if (chunk->len > 0) {
        piece_table_append_original(app->piece_table, chunk->str, chunk->len);
    }

    if (app->loaded_line_count == 0) {
        app->buffer_first_line_number = 1;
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

    if (reached_end || (chunk_line_count == 0 && !local_cancelled)) {
        clear_lazy_loader(app);
    } else {
        set_load_more_available(app, TRUE);
    }

    refresh_loaded_buffer_ui(app);

    if (update_status) {
        if (local_cancelled) {
            set_status(app, "Loading stopped.");
        } else if (app->loaded_line_count == 0) {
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

    if (cancelled != NULL) {
        *cancelled = local_cancelled;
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
