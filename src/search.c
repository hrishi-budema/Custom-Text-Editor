#include "search.h"

#include <string.h>

static const gchar *get_find_text(AppWidgets *app) {
    return gtk_editable_get_text(GTK_EDITABLE(app->find_entry));
}

static const gchar *get_replace_text(AppWidgets *app) {
    return gtk_editable_get_text(GTK_EDITABLE(app->replace_entry));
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
    GtkTextIter sel_start, sel_end;
    gchar *selected_text = NULL;
    gboolean matches;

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
    GtkTextIter search_start, match_start, match_end;
    gint count = 0;
    gchar *status_message = NULL;

    if (needle == NULL || *needle == '\0') {
        set_status(app, "Enter text to replace.");
        return;
    }

    if (replacement == NULL) {
        replacement = "";
    }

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
