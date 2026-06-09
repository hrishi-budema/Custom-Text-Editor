#include "search.h"
#include "tabs.h"

#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

enum {
    FIND_IN_FILES_MAX_RESULTS = 500,
    FIND_IN_FILES_MAX_FILE_BYTES = 8 * 1024 * 1024
};

typedef struct {
    AppWidgets *app;
    GtkWindow  *dialog;
    GtkEntry   *query_entry;
    GtkCheckButton *case_check;
    GtkListBox *results_list;
    GtkLabel   *summary_label;
    gchar      *target_path;
    gchar      *target_display_name;
    TabData    *target_tab;
    gboolean    use_live_buffer;
} FindInFilesDialogData;

typedef struct {
    gchar *path;
    gchar *needle;
    gint   line_number;
    gint   column_number;
    gsize  needle_chars;
} FindInFilesResult;

typedef struct {
    FindInFilesDialogData *dialog;
    const gunichar        *needle_chars;
    gsize                  needle_length;
    gboolean               case_insensitive;
    const gchar           *needle_text;
    const gchar           *document_label;
    const gchar           *root_path;
    gint                   matches_found;
    gint                   files_with_matches;
    gint                   files_scanned;
    gint                   skipped_hidden_dirs;
    gint                   skipped_large_files;
    gint                   skipped_binary_files;
    gint                   skipped_other_files;
    gboolean               hit_result_limit;
} FindInFilesSearchState;

static const gchar *get_find_text(AppWidgets *app) {
    return gtk_editable_get_text(GTK_EDITABLE(app->find_entry));
}

static const gchar *get_replace_text(AppWidgets *app) {
    return gtk_editable_get_text(GTK_EDITABLE(app->replace_entry));
}

static GtkTextSearchFlags get_search_flags(AppWidgets *app) {
    GtkTextSearchFlags flags =
        GTK_TEXT_SEARCH_TEXT_ONLY | GTK_TEXT_SEARCH_VISIBLE_ONLY;
    if (app->search_case_insensitive)
        flags |= GTK_TEXT_SEARCH_CASE_INSENSITIVE;
    return flags;
}

static void clear_search_highlight(AppWidgets *app) {
    GtkTextIter start, end;
    gtk_text_buffer_get_bounds(app->buffer, &start, &end);
    gtk_text_buffer_remove_tag(app->buffer, app->search_tag, &start, &end);
}

static void highlight_match(AppWidgets *app,
                             const GtkTextIter *match_start,
                             const GtkTextIter *match_end) {
    clear_search_highlight(app);
    gtk_text_buffer_apply_tag(app->buffer, app->search_tag,
                               match_start, match_end);
    gtk_text_buffer_select_range(app->buffer, match_start, match_end);
    gtk_text_view_scroll_to_iter(GTK_TEXT_VIEW(app->text_view),
                                  (GtkTextIter *)match_start,
                                  0.1, FALSE, 0.0, 0.0);
}

static gboolean ensure_line_loaded(AppWidgets *app, gint zero_based_line) {
    while (app->lazy_stream != NULL && (gint)app->loaded_line_count <= zero_based_line) {
        if (!load_next_chunk(app, FALSE)) {
            return FALSE;
        }
    }

    return TRUE;
}

static gboolean reveal_match(AppWidgets *app, gint line_number,
                             gint column_number, gsize needle_chars) {
    gint zero_based_line = line_number - 1;
    gint zero_based_col  = MAX(column_number - 1, 0);

    if (line_number < 1 || column_number < 1) {
        return FALSE;
    }

    if (!ensure_line_loaded(app, zero_based_line)) {
        return FALSE;
    }

    if (zero_based_line >= gtk_text_buffer_get_line_count(app->buffer)) {
        return FALSE;
    }

    GtkTextIter start, end;
    gtk_text_buffer_get_iter_at_line(app->buffer, &start, zero_based_line);
    end = start;

    gtk_text_iter_forward_chars(&start, zero_based_col);
    end = start;
    if (needle_chars > 0) {
        gtk_text_iter_forward_chars(&end, (gint)needle_chars);
    }

    highlight_match(app, &start, &end);
    gtk_text_buffer_place_cursor(app->buffer, &start);
    gtk_widget_grab_focus(app->text_view);
    return TRUE;
}

static void find_in_files_result_free(gpointer data) {
    FindInFilesResult *result = data;
    if (result == NULL) return;
    g_free(result->path);
    g_free(result->needle);
    g_free(result);
}

static void find_in_files_dialog_data_free(gpointer data) {
    FindInFilesDialogData *dialog = data;

    if (dialog == NULL) {
        return;
    }

    g_free(dialog->target_path);
    g_free(dialog->target_display_name);
    g_free(dialog);
}

static void clear_results_list(GtkListBox *list_box) {
    GtkWidget *child = gtk_widget_get_first_child(GTK_WIDGET(list_box));

    while (child != NULL) {
        GtkWidget *next = gtk_widget_get_next_sibling(child);
        gtk_list_box_remove(list_box, child);
        child = next;
    }
}

static gboolean current_tab_is_blank(AppWidgets *app) {
    GtkTextIter start, end;

    if (app->current_file != NULL || app->is_modified) {
        return FALSE;
    }

    gtk_text_buffer_get_bounds(app->buffer, &start, &end);
    return gtk_text_iter_equal(&start, &end);
}

static gint find_tab_index_by_pointer(AppWidgets *app, TabData *target) {
    if (target == NULL) {
        return -1;
    }

    for (guint i = 0; i < app->tabs->len; i++) {
        if (g_ptr_array_index(app->tabs, i) == target) {
            return (gint)i;
        }
    }

    return -1;
}

static gint find_reusable_tab_for_file(AppWidgets *app, const gchar *path) {
    for (guint i = 0; i < app->tabs->len; i++) {
        TabData *tab = g_ptr_array_index(app->tabs, i);
        const gchar *tab_file = (i == (guint)app->current_tab_idx)
                            ? app->current_file
                            : tab->current_file;
        gboolean modified = (i == (guint)app->current_tab_idx)
                            ? app->is_modified
                            : tab->is_modified;

        if (tab_file != NULL && !modified && g_strcmp0(tab_file, path) == 0) {
            return (gint)i;
        }
    }

    return -1;
}

static gchar *get_initial_find_in_files_query(AppWidgets *app) {
    GtkTextIter start, end;

    if (gtk_text_buffer_get_selection_bounds(app->buffer, &start, &end)) {
        gchar *selected = gtk_text_buffer_get_text(app->buffer, &start, &end, FALSE);
        if (selected != NULL && *selected != '\0' && strchr(selected, '\n') == NULL) {
            return selected;
        }
        g_free(selected);
    }

    return g_strdup(get_find_text(app));
}

static gboolean should_skip_directory(const gchar *name) {
    static const gchar *skip_names[] = {
        ".git",
        ".idea",
        ".doxygen",
        "build",
        "build-wsl",
        "node_modules"
    };

    if (name == NULL || *name == '\0') {
        return FALSE;
    }

    if (name[0] == '.') {
        return TRUE;
    }

    for (guint i = 0; i < G_N_ELEMENTS(skip_names); i++) {
        if (g_strcmp0(name, skip_names[i]) == 0) {
            return TRUE;
        }
    }

    return FALSE;
}

static gchar *build_match_excerpt(const gchar *line, gint match_col_zero_based,
                                  gsize needle_chars) {
    gint total_chars;
    gint start_char;
    gint end_char;
    const gchar *start_ptr;
    const gchar *end_ptr;
    gchar *snippet;
    gchar *excerpt;

    if (line == NULL || *line == '\0') {
        return g_strdup("(blank line)");
    }

    total_chars = (gint)g_utf8_strlen(line, -1);
    start_char = MAX(match_col_zero_based - 30, 0);
    end_char = MIN(match_col_zero_based + (gint)needle_chars + 60, total_chars);

    start_ptr = g_utf8_offset_to_pointer(line, start_char);
    end_ptr = g_utf8_offset_to_pointer(line, end_char);
    snippet = g_strndup(start_ptr, (gsize)(end_ptr - start_ptr));
    g_strdelimit(snippet, "\t", ' ');

    excerpt = g_strdup_printf("%s%s%s",
                              start_char > 0 ? "..." : "",
                              snippet,
                              end_char < total_chars ? "..." : "");
    g_free(snippet);
    return excerpt;
}

static gboolean line_matches_at(const gunichar *line_chars, gsize line_length,
                                gsize start_idx, const gunichar *needle_chars,
                                gsize needle_length, gboolean case_insensitive) {
    for (gsize j = 0; j < needle_length; j++) {
        gunichar a = line_chars[start_idx + j];
        gunichar b = needle_chars[j];

        if (case_insensitive) {
            a = g_unichar_tolower(a);
            b = g_unichar_tolower(b);
        }

        if (a != b) {
            return FALSE;
        }
    }

    return TRUE;
}

static void append_result_row(FindInFilesSearchState *state, const gchar *path,
                              gint line_number, gint column_number,
                              const gchar *line_text) {
    FindInFilesResult *result = g_new0(FindInFilesResult, 1);
    GtkWidget *row = gtk_list_box_row_new();
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    GtkWidget *location_label;
    GtkWidget *snippet_label;
    gchar *location = g_strdup_printf("Line %d, Column %d",
                                      line_number, column_number);
    gchar *excerpt = build_match_excerpt(line_text, column_number - 1,
                                         state->needle_length);

    result->path = g_strdup(path);
    result->needle = g_strdup(state->needle_text);
    result->line_number = line_number;
    result->column_number = column_number;
    result->needle_chars = state->needle_length;

    location_label = gtk_label_new(location);
    snippet_label = gtk_label_new(excerpt);

    gtk_label_set_xalign(GTK_LABEL(location_label), 0.0f);
    gtk_label_set_xalign(GTK_LABEL(snippet_label), 0.0f);
    gtk_label_set_wrap(GTK_LABEL(snippet_label), TRUE);
    gtk_widget_set_tooltip_text(location_label, path);

    gtk_widget_set_margin_top(box, 6);
    gtk_widget_set_margin_bottom(box, 6);
    gtk_widget_set_margin_start(box, 10);
    gtk_widget_set_margin_end(box, 10);

    gtk_box_append(GTK_BOX(box), location_label);
    gtk_box_append(GTK_BOX(box), snippet_label);
    gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), box);
    g_object_set_data_full(G_OBJECT(row), "find-in-files-result",
                           result, find_in_files_result_free);
    gtk_list_box_append(state->dialog->results_list, row);

    g_free(excerpt);
    g_free(location);
}

static gboolean scan_line_for_matches(FindInFilesSearchState *state,
                                      const gchar *path, gint line_number,
                                      const gchar *line_text) {
    glong line_length_long = 0;
    gunichar *line_chars = g_utf8_to_ucs4_fast(line_text, -1, &line_length_long);
    gsize line_length = (gsize)line_length_long;
    gboolean found_match = FALSE;

    if (line_chars == NULL || state->needle_length == 0 || line_length < state->needle_length) {
        g_free(line_chars);
        return FALSE;
    }

    for (gsize i = 0; i + state->needle_length <= line_length; ) {
        if (line_matches_at(line_chars, line_length, i,
                            state->needle_chars, state->needle_length,
                            state->case_insensitive)) {
            append_result_row(state, path, line_number, (gint)i + 1, line_text);
            state->matches_found++;
            found_match = TRUE;

            if (state->matches_found >= FIND_IN_FILES_MAX_RESULTS) {
                state->hit_result_limit = TRUE;
                break;
            }

            i += MAX(state->needle_length, 1u);
        } else {
            i++;
        }
    }

    g_free(line_chars);
    return found_match;
}

static gboolean ensure_document_fully_loaded(AppWidgets *app) {
    while (app->lazy_stream != NULL) {
        if (!load_next_chunk(app, FALSE)) {
            return FALSE;
        }
    }

    return TRUE;
}

static void search_buffer_for_matches(GtkTextBuffer *buffer, const gchar *path,
                                      FindInFilesSearchState *state) {
    gboolean file_had_match = FALSE;
    gint line_count = gtk_text_buffer_get_line_count(buffer);

    state->files_scanned++;

    for (gint line = 0; line < line_count && !state->hit_result_limit; line++) {
        GtkTextIter start, end;
        gchar *line_text;

        gtk_text_buffer_get_iter_at_line(buffer, &start, line);
        end = start;

        if (!gtk_text_iter_ends_line(&end)) {
            gtk_text_iter_forward_to_line_end(&end);
        }

        line_text = gtk_text_buffer_get_text(buffer, &start, &end, FALSE);
        if (scan_line_for_matches(state, path, line + 1, line_text)) {
            file_had_match = TRUE;
        }
        g_free(line_text);
    }

    if (file_had_match) {
        state->files_with_matches++;
    }
}

static void search_file_for_matches(GFile *file, FindInFilesSearchState *state) {
    gchar *path = g_file_get_path(file);
    FILE *stream;
    int fd;
    gboolean file_had_match = FALSE;
    gint line_number = 0;
    char *line = NULL;
    size_t capacity = 0;

    if (path == NULL) {
        state->skipped_other_files++;
        return;
    }

    fd = open(path, O_RDONLY);
    if (fd < 0) {
        state->skipped_other_files++;
        g_free(path);
        return;
    }

    stream = fdopen(fd, "r");
    if (stream == NULL) {
        close(fd);
        state->skipped_other_files++;
        g_free(path);
        return;
    }

    state->files_scanned++;

    while (!state->hit_result_limit) {
        if (getline(&line, &capacity, stream) < 0) {
            break;
        }

        line_number++;
        if (scan_line_for_matches(state, path, line_number, line)) {
            file_had_match = TRUE;
        }
    }

    if (file_had_match) {
        state->files_with_matches++;
    }
    g_free(line);
    fclose(stream);
    g_free(path);
}

static void search_directory_recursive(GFile *dir, FindInFilesSearchState *state) {
    GError *error = NULL;
    GFileEnumerator *enumerator = g_file_enumerate_children(
        dir,
        G_FILE_ATTRIBUTE_STANDARD_NAME ","
        G_FILE_ATTRIBUTE_STANDARD_TYPE ","
        G_FILE_ATTRIBUTE_STANDARD_SIZE ","
        G_FILE_ATTRIBUTE_STANDARD_IS_HIDDEN ","
        G_FILE_ATTRIBUTE_STANDARD_IS_BACKUP,
        G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS,
        NULL,
        &error
    );

    if (enumerator == NULL) {
        g_clear_error(&error);
        return;
    }

    while (!state->hit_result_limit) {
        GFileInfo *info = g_file_enumerator_next_file(enumerator, NULL, &error);
        const gchar *name;
        gboolean hidden;
        GFileType type;

        if (info == NULL) {
            break;
        }

        name = g_file_info_get_name(info);
        hidden = g_file_info_get_is_hidden(info) || g_file_info_get_is_backup(info);
        type = g_file_info_get_file_type(info);

        if (type == G_FILE_TYPE_DIRECTORY) {
            if (hidden || should_skip_directory(name)) {
                state->skipped_hidden_dirs++;
            } else {
                GFile *child = g_file_get_child(dir, name);
                search_directory_recursive(child, state);
                g_object_unref(child);
            }
        } else if (type == G_FILE_TYPE_REGULAR) {
            if ((guint64)g_file_info_get_size(info) > FIND_IN_FILES_MAX_FILE_BYTES) {
                state->skipped_large_files++;
            } else {
                GFile *child = g_file_get_child(dir, name);
                search_file_for_matches(child, state);
                g_object_unref(child);
            }
        }

        g_object_unref(info);
    }

    if (error != NULL) {
        g_clear_error(&error);
    }

    g_object_unref(enumerator);
}

static gchar *build_find_in_files_summary(const FindInFilesSearchState *state) {
    GString *summary = g_string_new(NULL);
    const gchar *document_label =
        state->document_label != NULL ? state->document_label : "the current document";

    if (state->files_scanned == 0) {
        g_string_append_printf(summary, "Could not search %s.", document_label);
        return g_string_free(summary, FALSE);
    }

    if (state->matches_found == 0) {
        g_string_append_printf(summary, "No matches found in %s.", document_label);
    } else {
        g_string_append_printf(summary,
                               "Found %d match%s in %s.",
                               state->matches_found,
                               state->matches_found == 1 ? "" : "es",
                               document_label);
    }

    if (state->hit_result_limit) {
        g_string_append_printf(summary,
                               " Showing the first %d results.",
                               FIND_IN_FILES_MAX_RESULTS);
    } else if (state->matches_found > 0) {
        g_string_append(summary, " Click a result to jump to it.");
    }

    return g_string_free(summary, FALSE);
}

static void on_find_in_files_row_activated(GtkListBox *list_box,
                                           GtkListBoxRow *row,
                                           gpointer user_data) {
    FindInFilesDialogData *dialog = user_data;
    FindInFilesResult *result =
        g_object_get_data(G_OBJECT(row), "find-in-files-result");
    AppWidgets *app = dialog->app;
    gint reusable_tab_idx;

    (void)list_box;

    if (result == NULL) {
        return;
    }

    reusable_tab_idx = find_tab_index_by_pointer(app, dialog->target_tab);

    if (reusable_tab_idx >= 0 && reusable_tab_idx != app->current_tab_idx) {
        tab_switch(app, reusable_tab_idx);
        gtk_notebook_set_current_page(GTK_NOTEBOOK(app->notebook),
                                      reusable_tab_idx);
    } else if (reusable_tab_idx < 0 && result->path != NULL) {
        reusable_tab_idx = find_reusable_tab_for_file(app, result->path);

        if (reusable_tab_idx >= 0) {
            if (reusable_tab_idx != app->current_tab_idx) {
                tab_switch(app, reusable_tab_idx);
                gtk_notebook_set_current_page(GTK_NOTEBOOK(app->notebook),
                                              reusable_tab_idx);
            }
        } else if (!current_tab_is_blank(app)) {
            tab_new(app);
        }

        if (reusable_tab_idx < 0) {
            load_file_into_buffer_path(app, result->path);
        }
    }

    if (reusable_tab_idx < 0 && result->path == NULL) {
        set_status(app, "The searched document is no longer open.");
        return;
    }

    gtk_editable_set_text(GTK_EDITABLE(app->find_entry), result->needle);
    gtk_search_bar_set_search_mode(GTK_SEARCH_BAR(app->find_bar), TRUE);

    if (reveal_match(app, result->line_number,
                     result->column_number, result->needle_chars)) {
        gchar *status = g_strdup_printf("%s: line %d, column %d.",
                                        dialog->target_display_name,
                                        result->line_number,
                                        result->column_number);
        set_status(app, status);
        g_free(status);
    } else {
        set_status(app, "The match could not be highlighted.");
    }

    gtk_window_present(app->window);
}

static void run_find_in_files_search(FindInFilesDialogData *dialog) {
    gchar *query = g_strstrip(g_strdup(gtk_editable_get_text(
        GTK_EDITABLE(dialog->query_entry))));
    gunichar *needle_chars = NULL;
    glong needle_length_long = 0;
    gchar *summary = NULL;
    FindInFilesSearchState state;
    GFile *target_file = NULL;
    gint target_idx = -1;

    clear_results_list(dialog->results_list);

    if (*query == '\0') {
        gtk_label_set_text(dialog->summary_label, "Enter text to search.");
        g_free(query);
        return;
    }

    if (dialog->target_path == NULL || dialog->target_path[0] == '\0') {
        gtk_label_set_text(dialog->summary_label,
                           "Save the file before using find in current file.");
        g_free(query);
        return;
    }

    needle_chars = g_utf8_to_ucs4_fast(query, -1, &needle_length_long);
    if (needle_chars == NULL || needle_length_long <= 0) {
        gtk_label_set_text(dialog->summary_label, "Search text must be valid UTF-8.");
        g_free(needle_chars);
        g_free(query);
        return;
    }

    memset(&state, 0, sizeof(state));
    state.dialog = dialog;
    state.needle_chars = needle_chars;
    state.needle_length = (gsize)needle_length_long;
    state.case_insensitive = gtk_check_button_get_active(dialog->case_check);
    state.needle_text = query;
    state.document_label = dialog->target_display_name;

    gtk_label_set_text(dialog->summary_label, "Searching...");

    if (dialog->use_live_buffer) {
        target_idx = find_tab_index_by_pointer(dialog->app, dialog->target_tab);

        if (target_idx < 0) {
            summary = g_strdup("The searched document is no longer open.");
            gtk_label_set_text(dialog->summary_label, summary);
            set_status(dialog->app, summary);
            g_free(summary);
            g_free(needle_chars);
            g_free(query);
            return;
        }

        if (target_idx != dialog->app->current_tab_idx) {
            tab_switch(dialog->app, target_idx);
            gtk_notebook_set_current_page(GTK_NOTEBOOK(dialog->app->notebook),
                                          target_idx);
        }

        if (!ensure_document_fully_loaded(dialog->app)) {
            summary = g_strdup("The current document could not be fully loaded for searching.");
            gtk_label_set_text(dialog->summary_label, summary);
            set_status(dialog->app, summary);
            g_free(summary);
            g_free(needle_chars);
            g_free(query);
            return;
        }

        search_buffer_for_matches(dialog->app->buffer, dialog->target_path, &state);
    } else {
        target_file = g_file_new_for_path(dialog->target_path);
        search_file_for_matches(target_file, &state);
    }

    summary = build_find_in_files_summary(&state);
    gtk_label_set_text(dialog->summary_label, summary);
    set_status(dialog->app, summary);

    g_free(summary);
    if (target_file != NULL) {
        g_object_unref(target_file);
    }
    g_free(needle_chars);
    g_free(query);
}

static void on_find_in_files_search_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    run_find_in_files_search(user_data);
}

static void on_find_in_files_entry_activate(GtkEntry *entry, gpointer user_data) {
    (void)entry;
    run_find_in_files_search(user_data);
}

void open_find_in_files_dialog(AppWidgets *app) {
    FindInFilesDialogData *dialog = g_new0(FindInFilesDialogData, 1);
    GtkWidget *window = gtk_window_new();
    GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    GtkWidget *search_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *scope_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *query_label = gtk_label_new("Find what:");
    GtkWidget *scope_label = gtk_label_new("Look in:");
    GtkWidget *query_entry = gtk_entry_new();
    GtkWidget *scope_entry = gtk_entry_new();
    GtkWidget *case_check = gtk_check_button_new_with_label("Ignore case");
    GtkWidget *search_button = gtk_button_new_with_label("Find All");
    GtkWidget *summary_label = gtk_label_new(
        "Search every match in the current document. Click a result to jump to it.");
    GtkWidget *scroller = gtk_scrolled_window_new();
    GtkWidget *results_list = gtk_list_box_new();
    gchar *initial_query = get_initial_find_in_files_query(app);
    gchar *scope_text;

    dialog->app = app;
    dialog->dialog = GTK_WINDOW(window);
    dialog->query_entry = GTK_ENTRY(query_entry);
    dialog->case_check = GTK_CHECK_BUTTON(case_check);
    dialog->results_list = GTK_LIST_BOX(results_list);
    dialog->summary_label = GTK_LABEL(summary_label);
    dialog->target_path = g_strdup(app->current_file);
    dialog->target_display_name = get_document_name(app);
    dialog->target_tab =
        (app->current_tab_idx >= 0 && app->current_tab_idx < (gint)app->tabs->len)
        ? g_ptr_array_index(app->tabs, app->current_tab_idx)
        : NULL;
    dialog->use_live_buffer = (app->current_file == NULL || app->is_modified);

    scope_text = dialog->target_path != NULL
        ? g_strdup(dialog->target_path)
        : g_strdup_printf("%s (current unsaved tab)", dialog->target_display_name);

    g_object_set_data_full(G_OBJECT(window), "find-in-files-data",
                           dialog, find_in_files_dialog_data_free);

    gtk_window_set_title(GTK_WINDOW(window), "Find in Current File");
    gtk_window_set_transient_for(GTK_WINDOW(window), app->window);
    gtk_window_set_default_size(GTK_WINDOW(window), 760, 500);

    gtk_widget_set_margin_top(outer, 16);
    gtk_widget_set_margin_bottom(outer, 16);
    gtk_widget_set_margin_start(outer, 16);
    gtk_widget_set_margin_end(outer, 16);

    gtk_label_set_xalign(GTK_LABEL(query_label), 0.0f);
    gtk_label_set_xalign(GTK_LABEL(scope_label), 0.0f);
    gtk_label_set_xalign(GTK_LABEL(summary_label), 0.0f);
    gtk_label_set_wrap(GTK_LABEL(summary_label), TRUE);
    gtk_widget_set_hexpand(query_entry, TRUE);
    gtk_widget_set_hexpand(scope_entry, TRUE);
    gtk_widget_set_hexpand(scroller, TRUE);
    gtk_widget_set_vexpand(scroller, TRUE);
    gtk_widget_add_css_class(search_button, "suggested-action");

    gtk_entry_set_placeholder_text(GTK_ENTRY(query_entry), "Search text");
    gtk_editable_set_text(GTK_EDITABLE(query_entry), initial_query);
    gtk_editable_set_text(GTK_EDITABLE(scope_entry), scope_text);
    gtk_editable_set_editable(GTK_EDITABLE(scope_entry), FALSE);
    gtk_widget_set_can_focus(scope_entry, FALSE);
    gtk_widget_set_tooltip_text(scope_entry, scope_text);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(case_check),
                                app->search_case_insensitive);

    gtk_box_append(GTK_BOX(search_row), query_label);
    gtk_box_append(GTK_BOX(search_row), query_entry);
    gtk_box_append(GTK_BOX(search_row), case_check);

    gtk_box_append(GTK_BOX(scope_row), scope_label);
    gtk_box_append(GTK_BOX(scope_row), scope_entry);
    gtk_box_append(GTK_BOX(scope_row), search_button);

    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller), results_list);
    gtk_list_box_set_activate_on_single_click(GTK_LIST_BOX(results_list), TRUE);

    gtk_box_append(GTK_BOX(outer), search_row);
    gtk_box_append(GTK_BOX(outer), scope_row);
    gtk_box_append(GTK_BOX(outer), summary_label);
    gtk_box_append(GTK_BOX(outer), scroller);
    gtk_window_set_child(GTK_WINDOW(window), outer);

    g_signal_connect(search_button, "clicked",
                     G_CALLBACK(on_find_in_files_search_clicked), dialog);
    g_signal_connect(query_entry, "activate",
                     G_CALLBACK(on_find_in_files_entry_activate), dialog);
    g_signal_connect(results_list, "row-activated",
                     G_CALLBACK(on_find_in_files_row_activated), dialog);

    gtk_window_present(GTK_WINDOW(window));
    gtk_widget_grab_focus(query_entry);
    gtk_editable_select_region(GTK_EDITABLE(query_entry), 0, -1);

    g_free(initial_query);
    g_free(scope_text);
}

void search_find_next(AppWidgets *app) {
    const gchar *needle = get_find_text(app);
    GtkTextIter search_start, match_start, match_end;

    if (needle == NULL || *needle == '\0') {
        set_status(app, "Enter text to search.");
        return;
    }

    GtkTextSearchFlags flags = get_search_flags(app);

    if (!gtk_text_buffer_get_selection_bounds(app->buffer, NULL, &search_start)) {
        GtkTextMark *insert = gtk_text_buffer_get_insert(app->buffer);
        gtk_text_buffer_get_iter_at_mark(app->buffer, &search_start, insert);
    }

    if (gtk_text_iter_forward_search(&search_start, needle, flags,
                                     &match_start, &match_end, NULL)) {
        highlight_match(app, &match_start, &match_end);
        set_status(app, "Match found.");
        return;
    }

    gtk_text_buffer_get_start_iter(app->buffer, &search_start);

    if (gtk_text_iter_forward_search(&search_start, needle, flags,
                                     &match_start, &match_end, NULL)) {
        highlight_match(app, &match_start, &match_end);
        set_status(app, "Wrapped to beginning.");
        return;
    }

    clear_search_highlight(app);
    set_status(app, "No matches found.");
}

void search_find_prev(AppWidgets *app) {
    const gchar *needle = get_find_text(app);
    GtkTextIter search_start, match_start, match_end;

    if (needle == NULL || *needle == '\0') {
        set_status(app, "Enter text to search.");
        return;
    }

    GtkTextSearchFlags flags = get_search_flags(app);

    if (!gtk_text_buffer_get_selection_bounds(app->buffer, &search_start, NULL)) {
        GtkTextMark *insert = gtk_text_buffer_get_insert(app->buffer);
        gtk_text_buffer_get_iter_at_mark(app->buffer, &search_start, insert);
    }

    if (gtk_text_iter_backward_search(&search_start, needle, flags,
                                      &match_start, &match_end, NULL)) {
        highlight_match(app, &match_start, &match_end);
        set_status(app, "Match found.");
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
    set_status(app, "No matches found.");
}

void search_replace_current(AppWidgets *app) {
    const gchar *needle      = get_find_text(app);
    const gchar *replacement = get_replace_text(app);
    GtkTextIter  sel_start, sel_end;
    gchar       *selected_text = NULL;
    gboolean     matches;

    if (needle == NULL || *needle == '\0') {
        set_status(app, "Enter text to replace.");
        return;
    }

    if (!gtk_text_buffer_get_selection_bounds(app->buffer, &sel_start, &sel_end)) {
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
    GtkTextIter  search_start, match_start, match_end;
    gint         count = 0;
    gchar       *status_message = NULL;

    if (needle == NULL || *needle == '\0') {
        set_status(app, "Enter text to replace.");
        return;
    }

    if (replacement == NULL) replacement = "";

    GtkTextSearchFlags flags = get_search_flags(app);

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
        set_status(app, "No matches found.");
    } else {
        status_message = g_strdup_printf("Replaced %d occurrence%s.",
                                          count, count == 1 ? "" : "s");
        set_status(app, status_message);
        g_free(status_message);
    }
}
