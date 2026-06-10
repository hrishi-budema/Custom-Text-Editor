#include "search.h"

#include <fcntl.h>
#include <errno.h>
#include <string.h>
#include <unistd.h>

typedef struct {
    const gchar       *needle;
    GtkTextSearchFlags flags;
    gint               search_start_offset;
    gint               overlap_chars;
    gboolean           found;
    GtkTextIter        match_start;
    GtkTextIter        match_end;
} ForwardLazySearchContext;

typedef struct {
    GtkWindow *window;
    GtkLabel  *detail_label;
    GtkWidget *cancel_button;
    gboolean   cancelled;
    guint      cancel_timeout_id;
} SearchProgressDialog;

typedef struct {
    gboolean found;
    gsize    line_number;
    gint     match_char_offset;
    gint     match_char_length;
} DiskSearchMatch;

typedef enum {
    FILE_SEARCH_FIRST,
    FILE_SEARCH_LAST
} FileSearchMode;

enum {
    SEARCH_PROGRESS_INTERVAL = 1024
};

static const gchar *get_find_text(AppWidgets *app) {
    return gtk_editable_get_text(GTK_EDITABLE(app->find_entry));
}

static const gchar *get_replace_text(AppWidgets *app) {
    return gtk_editable_get_text(GTK_EDITABLE(app->replace_entry));
}

static gboolean can_search_directly_on_disk(const AppWidgets *app) {
    return app->current_file != NULL &&
           !app->is_modified &&
           (app->lazy_stream != NULL || app->virtual_window_active);
}

static void pump_search_events(void) {
    GMainContext *context = g_main_context_default();

    while (g_main_context_pending(context)) {
        g_main_context_iteration(context, FALSE);
    }
}

static gboolean on_search_progress_close_request(GtkWindow *window, gpointer user_data) {
    (void)window;
    ((SearchProgressDialog *)user_data)->cancelled = TRUE;
    return TRUE;
}

static void on_search_progress_cancel_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    ((SearchProgressDialog *)user_data)->cancelled = TRUE;
}

static gboolean enable_search_progress_cancel(gpointer user_data) {
    SearchProgressDialog *dialog = user_data;
    dialog->cancel_timeout_id = 0;
    gtk_widget_set_visible(dialog->cancel_button, TRUE);
    gtk_label_set_text(dialog->detail_label,
                       "Still searching. You can stop this search.");
    return G_SOURCE_REMOVE;
}

static SearchProgressDialog *search_progress_dialog_new(AppWidgets *app,
                                                        const gchar *operation) {
    GtkWidget *dialog_widget = gtk_window_new();
    GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    GtkWidget *spinner = gtk_spinner_new();
    GtkWidget *title_label =
        gtk_label_new(operation != NULL ? operation : "Searching...");
    GtkWidget *detail_label = gtk_label_new("Searching...");
    GtkWidget *cancel_button = gtk_button_new_with_label("Stop");
    SearchProgressDialog *dialog = g_new0(SearchProgressDialog, 1);

    gtk_window_set_title(GTK_WINDOW(dialog_widget), "Searching");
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
    dialog->cancel_timeout_id =
        g_timeout_add(20000, enable_search_progress_cancel, dialog);

    g_signal_connect(dialog_widget, "close-request",
                     G_CALLBACK(on_search_progress_close_request), dialog);
    g_signal_connect(cancel_button, "clicked",
                     G_CALLBACK(on_search_progress_cancel_clicked), dialog);

    gtk_window_present(GTK_WINDOW(dialog_widget));
    pump_search_events();

    return dialog;
}

static void search_progress_dialog_update(SearchProgressDialog *dialog,
                                          gsize line_number) {
    gchar *detail = g_strdup_printf("Scanned through line %zu.", line_number);
    gtk_label_set_text(dialog->detail_label, detail);
    g_free(detail);
}

static void search_progress_dialog_free(SearchProgressDialog *dialog) {
    if (dialog == NULL) {
        return;
    }

    if (dialog->cancel_timeout_id != 0) {
        g_source_remove(dialog->cancel_timeout_id);
    }

    gtk_window_destroy(dialog->window);
    g_free(dialog);
    pump_search_events();
}

static GtkTextSearchFlags get_search_flags(AppWidgets *app) {
    GtkTextSearchFlags flags =
        GTK_TEXT_SEARCH_TEXT_ONLY | GTK_TEXT_SEARCH_VISIBLE_ONLY;

    if (app->search_case_insensitive) {
        flags |= GTK_TEXT_SEARCH_CASE_INSENSITIVE;
    }

    return flags;
}

static void clear_search_highlight(AppWidgets *app) {
    GtkTextIter start, end;
    gtk_text_buffer_get_bounds(app->buffer, &start, &end);
    gtk_text_buffer_remove_tag(app->buffer, app->search_tag, &start, &end);
    app->has_search_match = FALSE;
    app->search_match_start_offset = -1;
    app->search_match_end_offset = -1;
}

static void highlight_match(AppWidgets *app,
                            const GtkTextIter *match_start,
                            const GtkTextIter *match_end) {
    GtkTextIter cursor = *match_end;

    clear_search_highlight(app);
    gtk_text_buffer_apply_tag(app->buffer, app->search_tag,
                              match_start, match_end);
    app->has_search_match = TRUE;
    app->search_match_start_offset = gtk_text_iter_get_offset((GtkTextIter *)match_start);
    app->search_match_end_offset = gtk_text_iter_get_offset((GtkTextIter *)match_end);
    gtk_text_buffer_place_cursor(app->buffer, &cursor);
    gtk_widget_grab_focus(app->text_view);
    gtk_text_view_scroll_to_iter(GTK_TEXT_VIEW(app->text_view),
                                 (GtkTextIter *)match_start,
                                 0.0, TRUE, 0.0, 0.15);
}

static gboolean get_active_search_match_iters(AppWidgets *app,
                                              GtkTextIter *match_start,
                                              GtkTextIter *match_end) {
    gint char_count = gtk_text_buffer_get_char_count(app->buffer);

    if (!app->has_search_match ||
        app->search_match_start_offset < 0 ||
        app->search_match_end_offset <= app->search_match_start_offset ||
        app->search_match_end_offset > char_count) {
        return FALSE;
    }

    gtk_text_buffer_get_iter_at_offset(app->buffer, match_start,
                                       app->search_match_start_offset);
    gtk_text_buffer_get_iter_at_offset(app->buffer, match_end,
                                       app->search_match_end_offset);
    return TRUE;
}

static gboolean chars_equal_for_search(gunichar a,
                                       gunichar b,
                                       gboolean case_insensitive) {
    if (!case_insensitive) {
        return a == b;
    }

    return g_unichar_tolower(a) == g_unichar_tolower(b);
}

static gboolean find_match_in_line(const gchar *line,
                                   const gchar *needle,
                                   gboolean case_insensitive,
                                   gboolean find_last,
                                   gint *match_char_offset,
                                   gint *match_char_length) {
    const gchar *line_pos = NULL;
    gint line_char_index = 0;
    gint needle_chars = (gint)g_utf8_strlen(needle, -1);
    gint found_offset = -1;

    if (needle == NULL || *needle == '\0' || needle_chars <= 0) {
        return FALSE;
    }

    for (line_pos = line; *line_pos != '\0'; line_pos = g_utf8_next_char(line_pos)) {
        const gchar *candidate = line_pos;
        const gchar *needle_pos = needle;
        gboolean matched = TRUE;

        if (*candidate == '\n' || *candidate == '\r') {
            break;
        }

        while (*needle_pos != '\0') {
            if (*candidate == '\0' || *candidate == '\n' || *candidate == '\r' ||
                !chars_equal_for_search(g_utf8_get_char(candidate),
                                        g_utf8_get_char(needle_pos),
                                        case_insensitive)) {
                matched = FALSE;
                break;
            }

            candidate = g_utf8_next_char(candidate);
            needle_pos = g_utf8_next_char(needle_pos);
        }

        if (matched) {
            found_offset = line_char_index;
            if (!find_last) {
                break;
            }
        }

        line_char_index++;
    }

    if (found_offset < 0) {
        return FALSE;
    }

    if (match_char_offset != NULL) {
        *match_char_offset = found_offset;
    }

    if (match_char_length != NULL) {
        *match_char_length = needle_chars;
    }

    return TRUE;
}

static void record_line_offset(AppWidgets *app,
                               gsize line_number,
                               goffset line_start_offset,
                               goffset next_line_offset) {
    if (app->line_index_offsets == NULL) {
        app->line_index_offsets = g_array_new(FALSE, FALSE, sizeof(goffset));
    }

    if (app->line_index_offsets->len + 1 == line_number) {
        g_array_append_val(app->line_index_offsets, line_start_offset);
        app->line_index_scan_offset = next_line_offset;
    }
}

static gboolean search_file_for_match(AppWidgets *app,
                                      const gchar *needle,
                                      FileSearchMode mode,
                                      gsize start_line,
                                      gsize end_line,
                                      const gchar *operation,
                                      DiskSearchMatch *match,
                                      gboolean *cancelled) {
    int fd = -1;
    FILE *stream = NULL;
    char *line = NULL;
    size_t capacity = 0;
    ssize_t length = 0;
    gsize current_line = 1;
    goffset current_offset = 0;
    gboolean local_cancelled = FALSE;
    SearchProgressDialog *dialog = NULL;
    if (match != NULL) {
        match->found = FALSE;
        match->line_number = 0;
        match->match_char_offset = -1;
        match->match_char_length = 0;
    }

    if (cancelled != NULL) {
        *cancelled = FALSE;
    }

    if (app->current_file == NULL || needle == NULL || *needle == '\0') {
        return FALSE;
    }

    fd = open(app->current_file, O_RDONLY);
    if (fd < 0) {
        set_status(app, g_strerror(errno));
        return FALSE;
    }

    if (start_line > 1 &&
        app->line_index_offsets != NULL &&
        start_line <= app->line_index_offsets->len) {
        current_offset =
            g_array_index(app->line_index_offsets, goffset, start_line - 1);
        current_line = start_line;

        if (lseek(fd, (off_t)current_offset, SEEK_SET) < 0) {
            set_status(app, g_strerror(errno));
            close(fd);
            return FALSE;
        }
    }

    stream = fdopen(fd, "r");
    if (stream == NULL) {
        set_status(app, g_strerror(errno));
        close(fd);
        return FALSE;
    }

    dialog = search_progress_dialog_new(app, operation);
    search_progress_dialog_update(dialog, current_line);

    while ((length = getline(&line, &capacity, stream)) >= 0) {
        goffset line_start_offset = current_offset;
        current_offset += (goffset)length;

        record_line_offset(app, current_line, line_start_offset, current_offset);

        if (current_line >= start_line &&
            (end_line == 0 || current_line <= end_line) &&
            find_match_in_line(line, needle,
                               app->search_case_insensitive,
                               mode == FILE_SEARCH_LAST,
                               match != NULL ? &match->match_char_offset : NULL,
                               match != NULL ? &match->match_char_length : NULL)) {
            if (match != NULL) {
                match->found = TRUE;
                match->line_number = current_line;
            }

            if (mode == FILE_SEARCH_FIRST) {
                break;
            }
        }

        if ((current_line % SEARCH_PROGRESS_INTERVAL) == 0) {
            search_progress_dialog_update(dialog, current_line);
            pump_search_events();

            if (dialog->cancelled) {
                local_cancelled = TRUE;
                break;
            }
        }

        if (end_line != 0 && current_line >= end_line) {
            break;
        }

        current_line++;
    }

    if (!local_cancelled && length < 0 &&
        app->line_index_offsets != NULL &&
        app->line_index_offsets->len == current_line - 1) {
        app->line_index_complete = TRUE;
        app->line_index_scan_offset = current_offset;
    }

    g_free(line);
    fclose(stream);
    search_progress_dialog_free(dialog);

    if (cancelled != NULL) {
        *cancelled = local_cancelled;
    }

    return !local_cancelled;
}

static gboolean highlight_match_at_line_offset(AppWidgets *app,
                                               gsize global_line,
                                               gint match_char_offset,
                                               gint match_char_length) {
    GtkTextIter line_start, match_start, match_end;
    gint local_line = (gint)(global_line - app->buffer_first_line_number);

    if (global_line < app->buffer_first_line_number ||
        local_line < 0 ||
        local_line >= gtk_text_buffer_get_line_count(app->buffer) ||
        match_char_offset < 0 ||
        match_char_length <= 0) {
        return FALSE;
    }

    gtk_text_buffer_get_iter_at_line(app->buffer, &line_start, local_line);
    match_start = line_start;
    match_end = line_start;

    gtk_text_iter_forward_chars(&match_start, match_char_offset);
    match_end = match_start;
    gtk_text_iter_forward_chars(&match_end, match_char_length);

    if (gtk_text_iter_compare(&match_start, &match_end) >= 0) {
        return FALSE;
    }

    highlight_match(app, &match_start, &match_end);
    return TRUE;
}

static gboolean highlight_nearest_match_in_loaded_buffer(AppWidgets *app,
                                                         const gchar *needle,
                                                         gsize preferred_global_line,
                                                         gboolean prefer_last) {
    GtkTextIter search_start, search_limit, match_start, match_end;
    GtkTextIter best_start, best_end;
    gboolean found = FALSE;
    gint best_distance = G_MAXINT;
    gint preferred_local_line = (gint)(preferred_global_line -
                                       app->buffer_first_line_number);

    gtk_text_buffer_get_start_iter(app->buffer, &search_start);
    gtk_text_buffer_get_end_iter(app->buffer, &search_limit);

    while (gtk_text_iter_forward_search(&search_start, needle, get_search_flags(app),
                                        &match_start, &match_end, &search_limit)) {
        gint candidate_line = gtk_text_iter_get_line(&match_start);
        gint distance = ABS(candidate_line - preferred_local_line);

        if (!found || distance < best_distance ||
            (distance == best_distance && prefer_last)) {
            best_start = match_start;
            best_end = match_end;
            best_distance = distance;
            found = TRUE;
        }

        search_start = match_end;
    }

    if (!found) {
        return FALSE;
    }

    highlight_match(app, &best_start, &best_end);
    return TRUE;
}

static gboolean jump_to_disk_search_match(AppWidgets *app,
                                          const gchar *needle,
                                          const DiskSearchMatch *match,
                                          gboolean prefer_last,
                                          gboolean wrapped,
                                          gboolean *cancelled) {
    if (match == NULL ||
        !goto_line_windowed(app, match->line_number,
                            "Loading the matching lines...",
                            cancelled)) {
        return FALSE;
    }

    if (!highlight_match_at_line_offset(app,
                                        match->line_number,
                                        match->match_char_offset,
                                        match->match_char_length) &&
        !highlight_nearest_match_in_loaded_buffer(app, needle,
                                                  match->line_number,
                                                  prefer_last)) {
        set_status(app, "Match found, but highlighting failed.");
        return TRUE;
    }

    set_status(app, wrapped ? "Wrapped to match." : "Match found.");
    return TRUE;
}

static gboolean find_next_in_newly_loaded_text(AppWidgets *app,
                                               gsize previous_loaded_line_count,
                                               gint previous_char_count,
                                               gpointer user_data) {
    ForwardLazySearchContext *context = user_data;
    GtkTextIter search_start;
    gint resume_offset =
        MAX(context->search_start_offset,
            previous_char_count - context->overlap_chars + 1);

    (void)previous_loaded_line_count;

    gtk_text_buffer_get_iter_at_offset(app->buffer, &search_start,
                                       MAX(resume_offset, 0));

    if (gtk_text_iter_forward_search(&search_start, context->needle,
                                     context->flags,
                                     &context->match_start,
                                     &context->match_end, NULL)) {
        context->found = TRUE;
        return TRUE;
    }

    return FALSE;
}

void search_find_next(AppWidgets *app) {
    const gchar *needle = get_find_text(app);
    GtkTextIter search_start, match_start, match_end;
    gboolean cancelled = FALSE;
    DiskSearchMatch disk_match = { FALSE, 0 };

    if (needle == NULL || *needle == '\0') {
        set_status(app, "Enter text to search.");
        return;
    }

    GtkTextSearchFlags flags = get_search_flags(app);

    if (app->has_search_match) {
        gtk_text_buffer_get_iter_at_offset(app->buffer, &search_start,
                                           app->search_match_end_offset);
    } else if (!gtk_text_buffer_get_selection_bounds(app->buffer, NULL, &search_start)) {
        GtkTextMark *insert = gtk_text_buffer_get_insert(app->buffer);
        gtk_text_buffer_get_iter_at_mark(app->buffer, &search_start, insert);
    }

    if (gtk_text_iter_forward_search(&search_start, needle, flags,
                                     &match_start, &match_end, NULL)) {
        highlight_match(app, &match_start, &match_end);
        set_status(app, "Match found.");
        return;
    }

    if (can_search_directly_on_disk(app)) {
        gsize next_scan_line =
            app->buffer_first_line_number +
            (gsize)gtk_text_buffer_get_line_count(app->buffer);

        if (!search_file_for_match(app, needle, FILE_SEARCH_FIRST,
                                   next_scan_line, 0,
                                   "Searching the rest of the file...",
                                   &disk_match, &cancelled)) {
            clear_search_highlight(app);
            set_status(app, "Search canceled.");
            return;
        }

        if (disk_match.found) {
            if (!jump_to_disk_search_match(app, needle, &disk_match,
                                           FALSE, FALSE, &cancelled)) {
                clear_search_highlight(app);
                set_status(app, "Search canceled.");
            }
            return;
        }

        if (!search_file_for_match(app, needle, FILE_SEARCH_FIRST,
                                   1, 0,
                                   "Wrapping search to the beginning...",
                                   &disk_match, &cancelled)) {
            clear_search_highlight(app);
            set_status(app, "Search canceled.");
            return;
        }

        if (disk_match.found) {
            if (!jump_to_disk_search_match(app, needle, &disk_match,
                                           FALSE, TRUE, &cancelled)) {
                clear_search_highlight(app);
                set_status(app, "Search canceled.");
            }
            return;
        }

        clear_search_highlight(app);
        set_status(app, "No matches found in the file.");
        return;
    }

    if (app->lazy_stream != NULL) {
        ForwardLazySearchContext context = {
            .needle = needle,
            .flags = flags,
            .search_start_offset = gtk_text_iter_get_offset(&search_start),
            .overlap_chars = MAX((gint)g_utf8_strlen(needle, -1), 1),
            .found = FALSE
        };

        if (!load_chunks_with_progress(app, "Searching the rest of the file...",
                                       find_next_in_newly_loaded_text,
                                       &context, &cancelled)) {
            clear_search_highlight(app);
            set_status(app, "Search canceled.");
            return;
        }

        if (context.found) {
            highlight_match(app, &context.match_start, &context.match_end);
            set_status(app, "Match found.");
            return;
        }
    }

    gtk_text_buffer_get_start_iter(app->buffer, &search_start);

    if (gtk_text_iter_forward_search(&search_start, needle, flags,
                                     &match_start, &match_end, NULL)) {
        highlight_match(app, &match_start, &match_end);
        set_status(app, "Wrapped to beginning.");
        return;
    }

    clear_search_highlight(app);
    set_status(app, "No matches found in the file.");
}

void search_find_prev(AppWidgets *app) {
    const gchar *needle = get_find_text(app);
    GtkTextIter search_start, match_start, match_end;
    gboolean cancelled = FALSE;
    DiskSearchMatch disk_match = { FALSE, 0 };

    if (needle == NULL || *needle == '\0') {
        set_status(app, "Enter text to search.");
        return;
    }

    GtkTextSearchFlags flags = get_search_flags(app);

    if (app->has_search_match) {
        gtk_text_buffer_get_iter_at_offset(app->buffer, &search_start,
                                           app->search_match_start_offset);
    } else if (!gtk_text_buffer_get_selection_bounds(app->buffer, &search_start, NULL)) {
        GtkTextMark *insert = gtk_text_buffer_get_insert(app->buffer);
        gtk_text_buffer_get_iter_at_mark(app->buffer, &search_start, insert);
    }

    if (gtk_text_iter_backward_search(&search_start, needle, flags,
                                      &match_start, &match_end, NULL)) {
        highlight_match(app, &match_start, &match_end);
        set_status(app, "Match found.");
        return;
    }

    if (can_search_directly_on_disk(app)) {
        gsize earlier_end_line =
            app->buffer_first_line_number > 1
            ? app->buffer_first_line_number - 1
            : 0;

        if (earlier_end_line > 0) {
            if (!search_file_for_match(app, needle, FILE_SEARCH_LAST,
                                       1, earlier_end_line,
                                       "Searching earlier lines...",
                                       &disk_match, &cancelled)) {
                clear_search_highlight(app);
                set_status(app, "Search canceled.");
                return;
            }

            if (disk_match.found) {
                if (!jump_to_disk_search_match(app, needle, &disk_match,
                                               TRUE, FALSE, &cancelled)) {
                    clear_search_highlight(app);
                    set_status(app, "Search canceled.");
                }
                return;
            }
        }

        if (!search_file_for_match(app, needle, FILE_SEARCH_LAST,
                                   1, 0,
                                   "Wrapping search to the end...",
                                   &disk_match, &cancelled)) {
            clear_search_highlight(app);
            set_status(app, "Search canceled.");
            return;
        }

        if (disk_match.found) {
            if (!jump_to_disk_search_match(app, needle, &disk_match,
                                           TRUE, TRUE, &cancelled)) {
                clear_search_highlight(app);
                set_status(app, "Search canceled.");
            }
            return;
        }

        clear_search_highlight(app);
        set_status(app, "No matches found in the file.");
        return;
    }

    if (app->lazy_stream != NULL &&
        !ensure_full_file_loaded_interactive(
            app,
            "Loading the rest of the file for reverse search...",
            &cancelled)) {
        clear_search_highlight(app);
        set_status(app, "Search canceled.");
        return;
    }

    gtk_text_buffer_get_end_iter(app->buffer, &search_start);

    if (gtk_text_iter_backward_search(&search_start, needle, flags,
                                      &match_start, &match_end, NULL)) {
        highlight_match(app, &match_start, &match_end);
        set_status(app, "Wrapped to end.");
        return;
    }

    clear_search_highlight(app);
    set_status(app, "No matches found in the file.");
}

void search_replace_current(AppWidgets *app) {
    const gchar *needle      = get_find_text(app);
    const gchar *replacement = get_replace_text(app);
    GtkTextIter sel_start, sel_end;
    gchar *selected_text = NULL;
    gboolean matches;
    gboolean cancelled = FALSE;

    if (app->virtual_window_active &&
        !ensure_normal_file_view(app, TRUE,
                                 "Loading the full file for replace...",
                                 &cancelled)) {
        set_status(app, "Replace canceled.");
        return;
    }

    if (needle == NULL || *needle == '\0') {
        set_status(app, "Enter text to replace.");
        return;
    }

    if (!get_active_search_match_iters(app, &sel_start, &sel_end) &&
        !gtk_text_buffer_get_selection_bounds(app->buffer, &sel_start, &sel_end)) {
        search_find_next(app);
        return;
    }

    selected_text = gtk_text_buffer_get_text(app->buffer, &sel_start, &sel_end, FALSE);

    if (app->search_case_insensitive) {
        gchar *a = g_utf8_casefold(selected_text, -1);
        gchar *b = g_utf8_casefold(needle, -1);
        matches = (g_strcmp0(a, b) == 0);
        g_free(a);
        g_free(b);
    } else {
        matches = (strcmp(selected_text, needle) == 0);
    }

    g_free(selected_text);

    if (!matches) {
        search_find_next(app);
        return;
    }

    gtk_text_buffer_begin_user_action(app->buffer);
    gtk_text_buffer_delete(app->buffer, &sel_start, &sel_end);
    gtk_text_buffer_insert(app->buffer, &sel_start,
                           replacement != NULL ? replacement : "", -1);
    gtk_text_buffer_end_user_action(app->buffer);

    set_status(app, "Replaced.");
    search_find_next(app);
}

void search_replace_all(AppWidgets *app) {
    const gchar *needle      = get_find_text(app);
    const gchar *replacement = get_replace_text(app);
    GtkTextIter search_start, match_start, match_end;
    gint count = 0;
    gchar *status_message = NULL;
    gboolean cancelled = FALSE;

    if (app->virtual_window_active &&
        !ensure_normal_file_view(app, TRUE,
                                 "Loading the full file for Replace All...",
                                 &cancelled)) {
        set_status(app, "Replace All canceled.");
        return;
    }

    if (needle == NULL || *needle == '\0') {
        set_status(app, "Enter text to replace.");
        return;
    }

    if (replacement == NULL) {
        replacement = "";
    }

    GtkTextSearchFlags flags = get_search_flags(app);

    if (app->lazy_stream != NULL &&
        !ensure_full_file_loaded_interactive(
            app,
            "Loading the rest of the file for Replace All...",
            &cancelled)) {
        clear_search_highlight(app);
        set_status(app, "Replace All canceled.");
        return;
    }

    clear_search_highlight(app);
    gtk_text_buffer_get_start_iter(app->buffer, &search_start);
    gtk_text_buffer_begin_user_action(app->buffer);

    while (gtk_text_iter_forward_search(&search_start, needle, flags,
                                        &match_start, &match_end, NULL)) {
        gtk_text_buffer_delete(app->buffer, &match_start, &match_end);
        gtk_text_buffer_insert(app->buffer, &match_start, replacement, -1);
        search_start = match_start;
        gtk_text_iter_forward_chars(&search_start,
                                    (gint)g_utf8_strlen(replacement, -1));
        count++;
    }

    gtk_text_buffer_end_user_action(app->buffer);

    if (count == 0) {
        set_status(app, "No matches found in the file.");
    } else {
        status_message = g_strdup_printf("Replaced %d occurrence%s.",
                                         count, count == 1 ? "" : "s");
        set_status(app, status_message);
        g_free(status_message);
    }
}
