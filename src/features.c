#include "features.h"
#include "highlight.h"
#include "tabs.h"

#include <pango/pangocairo.h>
#include <string.h>

#define RECENT_MAX 10

static void refresh_font_dependent_widgets(AppWidgets *app) {
    guint i;

    update_stats(app);

    for (i = 0; app->tabs != NULL && i < app->tabs->len; i++) {
        TabData *tab = g_ptr_array_index(app->tabs, i);
        gtk_widget_queue_draw(tab->line_number_area);
    }
}

/* Dynamic CSS (font + dark/light colours) */

void update_dynamic_css(AppWidgets *app) {
    const gchar *tv_bg  = app->dark_mode ? "#1e1e1e" : "#ffffff";
    const gchar *tv_fg  = app->dark_mode ? "#d4d4d4" : "#1a1a1a";
    const gchar *ln_bg  = app->dark_mode ? "#252526" : "#f0f0f0";

    gchar *css = g_strdup_printf(
        "textview, textview text {"
        "  font-family: %s;"
        "  font-size: %dpt;"
        "  background-color: %s;"
        "  color: %s;"
        "}"
        ".line-numbers { background-color: %s; }",
        app->font_family, app->font_size,
        tv_bg, tv_fg, ln_bg);

    gtk_css_provider_load_from_data(app->font_provider, css, -1);
    g_free(css);
}

/* Auto-save */

#define AUTO_SAVE_INTERVAL_SECS 30

static gboolean autosave_tick(gpointer user_data) {
    AppWidgets *app = user_data;
    if (!app->auto_save_enabled) return G_SOURCE_REMOVE;
    if (app->current_file != NULL && app->is_modified)
        if (save_buffer_to_file_path(app, app->current_file))
            set_status(app, "Auto-saved.");
    return G_SOURCE_CONTINUE;
}

void autosave_set_enabled(AppWidgets *app, gboolean enabled) {
    if (app->auto_save_enabled == enabled) return;
    app->auto_save_enabled = enabled;

    if (!enabled) {
        if (app->auto_save_timer_id != 0) {
            g_source_remove(app->auto_save_timer_id);
            app->auto_save_timer_id = 0;
        }
        set_status(app, "Auto-save off.");
        return;
    }

    app->auto_save_timer_id =
        g_timeout_add_seconds(AUTO_SAVE_INTERVAL_SECS, autosave_tick, app);
    set_status(app, "Auto-save on (every 30 s).");
}

/* Init / free */

void features_init(AppWidgets *app) {
    app->font_size        = 11;
    app->font_family      = g_strdup("Monospace");
    app->dark_mode        = FALSE;
    app->word_wrap        = FALSE;
    app->highlight_line   = FALSE;
    app->read_only        = FALSE;
    app->buffer_first_line_number = 1;
    app->lazy_load_lines_per_chunk = DEFAULT_LAZY_LOAD_LINES_PER_CHUNK;
    app->recent_files     = g_ptr_array_new_with_free_func(g_free);
    app->auto_save_enabled  = TRUE;
    app->auto_save_timer_id =
        g_timeout_add_seconds(AUTO_SAVE_INTERVAL_SECS, autosave_tick, app);

    app->font_provider = gtk_css_provider_new();
    gtk_style_context_add_provider_for_display(
        gdk_display_get_default(),
        GTK_STYLE_PROVIDER(app->font_provider),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 1);

    update_dynamic_css(app);
    load_recent_files(app);
}

void features_free(AppWidgets *app) {
    if (app->font_provider != NULL) {
        gtk_style_context_remove_provider_for_display(
            gdk_display_get_default(),
            GTK_STYLE_PROVIDER(app->font_provider));
        g_object_unref(app->font_provider);
        app->font_provider = NULL;
    }

    g_free(app->font_family);
    app->font_family = NULL;

    if (app->recent_files != NULL) {
        g_ptr_array_free(app->recent_files, TRUE);
        app->recent_files = NULL;
    }

    g_free(app->pending_recent_file);
    app->pending_recent_file = NULL;

    if (app->auto_save_timer_id != 0) {
        g_source_remove(app->auto_save_timer_id);
        app->auto_save_timer_id = 0;
    }
}

/* Zoom */

void apply_zoom(AppWidgets *app, gint delta) {
    app->font_size = CLAMP(app->font_size + delta, 6, 72);
    update_dynamic_css(app);
    refresh_font_dependent_widgets(app);
}

/* Font picker */

#if GTK_CHECK_VERSION(4, 10, 0)

static void on_font_chosen(GObject *source, GAsyncResult *result,
                            gpointer user_data) {
    AppWidgets *app = user_data;
    GtkFontDialog *dialog = GTK_FONT_DIALOG(source);
    GError *error = NULL;

    PangoFontDescription *desc =
        gtk_font_dialog_choose_font_finish(dialog, result, &error);

    if (desc != NULL) {
        g_free(app->font_family);
        app->font_family = g_strdup(pango_font_description_get_family(desc));
        gint sz = pango_font_description_get_size(desc) / PANGO_SCALE;
        app->font_size = (sz > 0) ? sz : 11;
        update_dynamic_css(app);
        refresh_font_dependent_widgets(app);
        pango_font_description_free(desc);
    }

    if (error != NULL) g_error_free(error);
    g_object_unref(dialog);
}

void show_font_dialog(AppWidgets *app) {
    GtkFontDialog *dialog = gtk_font_dialog_new();
    gchar *font_str = g_strdup_printf("%s %d", app->font_family, app->font_size);
    PangoFontDescription *desc = pango_font_description_from_string(font_str);
    g_free(font_str);
    gtk_font_dialog_choose_font(dialog, GTK_WINDOW(app->window), desc,
                                 NULL, on_font_chosen, app);
    pango_font_description_free(desc);
}

#else

G_GNUC_BEGIN_IGNORE_DEPRECATIONS

static void on_font_response(GtkDialog *dialog, gint response,
                              gpointer user_data) {
    AppWidgets *app = user_data;

    if (response == GTK_RESPONSE_OK) {
        gchar *font = gtk_font_chooser_get_font(GTK_FONT_CHOOSER(dialog));

        if (font != NULL) {
            PangoFontDescription *desc = pango_font_description_from_string(font);
            g_free(app->font_family);
            app->font_family = g_strdup(pango_font_description_get_family(desc));
            gint sz = pango_font_description_get_size(desc) / PANGO_SCALE;
            app->font_size = (sz > 0) ? sz : 11;
            update_dynamic_css(app);
            refresh_font_dependent_widgets(app);
            pango_font_description_free(desc);
            g_free(font);
        }
    }

    gtk_window_destroy(GTK_WINDOW(dialog));
}

void show_font_dialog(AppWidgets *app) {
    GtkWidget *dialog =
        gtk_font_chooser_dialog_new("Choose Font", app->window);
    gchar *font_str =
        g_strdup_printf("%s %d", app->font_family, app->font_size);
    gtk_font_chooser_set_font(GTK_FONT_CHOOSER(dialog), font_str);
    g_free(font_str);
    g_signal_connect(dialog, "response", G_CALLBACK(on_font_response), app);
    gtk_window_present(GTK_WINDOW(dialog));
}

G_GNUC_END_IGNORE_DEPRECATIONS

#endif

/* Dark mode */

void toggle_dark_mode(AppWidgets *app, gboolean active) {
    app->dark_mode = active;

    GtkSettings *settings = gtk_settings_get_default();
    g_object_set(settings, "gtk-application-prefer-dark-theme", active, NULL);

    update_dynamic_css(app);

    if (app->current_line_tag != NULL) {
        g_object_set(app->current_line_tag,
                     "background", active ? "#2a3f5f" : "#e8f0fe", NULL);
    }

    update_current_line_highlight(app);
    highlight_update_colors(app);
    gtk_widget_queue_draw(app->line_number_area);
}

/* Word wrap */

void toggle_word_wrap(AppWidgets *app, gboolean active) {
    guint i;

    app->word_wrap = active;

    for (i = 0; app->tabs != NULL && i < app->tabs->len; i++) {
        TabData *tab = g_ptr_array_index(app->tabs, i);

        gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(tab->text_view),
            active ? GTK_WRAP_WORD_CHAR : GTK_WRAP_NONE);
        gtk_widget_queue_draw(tab->line_number_area);
    }

    update_current_line_highlight(app);
    if (app->line_number_area != NULL) {
        gtk_widget_queue_draw(app->line_number_area);
    }
    set_status(app, active ? "Word wrap on." : "Word wrap off.");
}

/* Read-only */

void toggle_read_only(AppWidgets *app, gboolean active) {
    if (app->virtual_window_active && !active) {
        gtk_text_view_set_editable(GTK_TEXT_VIEW(app->text_view), FALSE);
        gtk_text_view_set_cursor_visible(GTK_TEXT_VIEW(app->text_view), FALSE);
        set_status(app, "Sparse view stays read-only. Load the full file to edit.");
        return;
    }

    app->read_only = active;
    gtk_text_view_set_editable(GTK_TEXT_VIEW(app->text_view), !active);
    gtk_text_view_set_cursor_visible(GTK_TEXT_VIEW(app->text_view), !active);
    set_status(app, active ? "Read-only mode on." : "Read-only mode off.");
}

/* Highlight current line */

void toggle_highlight_line(AppWidgets *app, gboolean active) {
    app->highlight_line = active;
    update_current_line_highlight(app);
}

void update_current_line_highlight(AppWidgets *app) {
    if (app->current_line_tag == NULL) return;

    GtkTextIter buf_start, buf_end;
    gtk_text_buffer_get_bounds(app->buffer, &buf_start, &buf_end);
    gtk_text_buffer_remove_tag(app->buffer, app->current_line_tag,
                                &buf_start, &buf_end);

    if (!app->highlight_line) return;

    GtkTextMark *ins = gtk_text_buffer_get_insert(app->buffer);
    GtkTextIter cursor;
    gtk_text_buffer_get_iter_at_mark(app->buffer, &cursor, ins);

    GtkTextIter line_start = cursor;
    GtkTextIter line_end   = cursor;
    gtk_text_iter_set_line_offset(&line_start, 0);

    if (!gtk_text_iter_ends_line(&line_end)) {
        gtk_text_iter_forward_to_line_end(&line_end);
    }

    gtk_text_buffer_apply_tag(app->buffer, app->current_line_tag,
                               &line_start, &line_end);
}

/* Recent files */

static gchar *get_recent_files_path(void) {
    return g_build_filename(g_get_user_cache_dir(),
                             "custom-text-editor", "recent.txt", NULL);
}

static void save_recent_files(AppWidgets *app) {
    gchar *path = get_recent_files_path();
    gchar *dir  = g_path_get_dirname(path);
    g_mkdir_with_parents(dir, 0755);
    g_free(dir);

    GString *content = g_string_new(NULL);

    for (guint i = 0; i < app->recent_files->len; i++) {
        g_string_append(content, g_ptr_array_index(app->recent_files, i));
        g_string_append_c(content, '\n');
    }

    g_file_set_contents(path, content->str, (gssize)content->len, NULL);
    g_string_free(content, TRUE);
    g_free(path);
}

void load_recent_files(AppWidgets *app) {
    gchar *path    = get_recent_files_path();
    gchar *content = NULL;

    if (!g_file_get_contents(path, &content, NULL, NULL)) {
        g_free(path);
        return;
    }

    g_free(path);

    gchar **lines = g_strsplit(content, "\n", -1);
    g_free(content);

    for (gint i = 0; lines[i] != NULL; i++) {
        g_strstrip(lines[i]);

        if (lines[i][0] == '\0') continue;
        if (!g_file_test(lines[i], G_FILE_TEST_EXISTS)) continue;
        if (app->recent_files->len >= RECENT_MAX) break;

        g_ptr_array_add(app->recent_files, g_strdup(lines[i]));
    }

    g_strfreev(lines);
}

static void on_recent_file_clicked(GtkButton *button, gpointer user_data) {
    AppWidgets *app = user_data;
    const gchar *fpath =
        g_object_get_data(G_OBJECT(button), "file-path");

    if (fpath == NULL) return;

    if (app->is_modified) {
        g_free(app->pending_recent_file);
        app->pending_recent_file = g_strdup(fpath);
        show_unsaved_changes_dialog(app, PENDING_ACTION_OPEN_RECENT);
    } else {
        load_file_into_buffer_path(app, fpath);
    }
}

void add_recent_file(AppWidgets *app, const gchar *path) {
    if (path == NULL || path[0] == '\0') return;

    for (guint i = 0; i < app->recent_files->len; i++) {
        if (g_strcmp0(g_ptr_array_index(app->recent_files, i), path) == 0) {
            g_ptr_array_remove_index(app->recent_files, i);
            break;
        }
    }

    g_ptr_array_insert(app->recent_files, 0, g_strdup(path));

    while (app->recent_files->len > RECENT_MAX) {
        g_ptr_array_remove_index(app->recent_files,
                                  app->recent_files->len - 1);
    }

    save_recent_files(app);
    rebuild_recent_files_menu(app);
}

void rebuild_recent_files_menu(AppWidgets *app) {
    if (app->recent_files_box == NULL) return;

    GtkWidget *child;
    while ((child = gtk_widget_get_first_child(app->recent_files_box)) != NULL) {
        gtk_box_remove(GTK_BOX(app->recent_files_box), child);
    }

    if (app->recent_files->len == 0) {
        GtkWidget *lbl = gtk_label_new("No recent files");
        gtk_widget_set_sensitive(lbl, FALSE);
        gtk_box_append(GTK_BOX(app->recent_files_box), lbl);
        return;
    }

    for (guint i = 0; i < app->recent_files->len; i++) {
        const gchar *fpath = g_ptr_array_index(app->recent_files, i);
        gchar *basename    = g_path_get_basename(fpath);
        GtkWidget *btn     = gtk_button_new_with_label(basename);
        gtk_widget_add_css_class(btn, "flat");
        gtk_widget_set_tooltip_text(btn, fpath);
        g_object_set_data_full(G_OBJECT(btn), "file-path",
                                g_strdup(fpath), g_free);
        g_signal_connect(btn, "clicked",
                          G_CALLBACK(on_recent_file_clicked), app);
        gtk_box_append(GTK_BOX(app->recent_files_box), btn);
        g_free(basename);
    }
}

/* Print */

typedef struct {
    gchar **lines;
    gint    n_lines;
    gint    lines_per_page;
} PrintData;

static void print_begin(GtkPrintOperation *op, GtkPrintContext *ctx,
                         gpointer data_ptr) {
    PrintData *data  = data_ptr;
    gdouble    height = gtk_print_context_get_height(ctx);

    data->lines_per_page = MAX(1, (gint)(height / 14.5));

    gint n_pages = (data->n_lines + data->lines_per_page - 1)
                   / data->lines_per_page;

    gtk_print_operation_set_n_pages(op, MAX(1, n_pages));
}

static void print_draw(GtkPrintOperation *op, GtkPrintContext *ctx,
                        gint page, gpointer data_ptr) {
    (void)op;
    PrintData  *data   = data_ptr;
    cairo_t    *cr     = gtk_print_context_get_cairo_context(ctx);
    PangoLayout *layout = gtk_print_context_create_pango_layout(ctx);

    PangoFontDescription *desc =
        pango_font_description_from_string("Monospace 10");
    pango_layout_set_font_description(layout, desc);
    pango_font_description_free(desc);
    pango_layout_set_width(
        layout,
        (gint)(gtk_print_context_get_width(ctx) * PANGO_SCALE));

    gint    start = page * data->lines_per_page;
    gint    end   = MIN(start + data->lines_per_page, data->n_lines);
    gdouble y     = 0.0;

    for (gint i = start; i < end; i++) {
        pango_layout_set_text(layout,
                               data->lines[i] ? data->lines[i] : "", -1);
        cairo_move_to(cr, 0, y);
        pango_cairo_show_layout(cr, layout);

        gint lw, lh;
        pango_layout_get_size(layout, &lw, &lh);
        y += (gdouble)lh / PANGO_SCALE;
    }

    g_object_unref(layout);
}

static void print_end(GtkPrintOperation *op, GtkPrintContext *ctx,
                       gpointer data_ptr) {
    (void)op;
    (void)ctx;
    PrintData *data = data_ptr;
    g_strfreev(data->lines);
    g_free(data);
}

void print_document(AppWidgets *app) {
    GtkTextIter start, end;
    gtk_text_buffer_get_bounds(app->buffer, &start, &end);
    gchar *text = gtk_text_buffer_get_text(app->buffer, &start, &end, FALSE);

    PrintData *data = g_new0(PrintData, 1);
    data->lines   = g_strsplit(text, "\n", -1);
    data->n_lines = (gint)g_strv_length(data->lines);
    g_free(text);

    GtkPrintOperation *op = gtk_print_operation_new();
    gchar *name = get_document_name(app);
    gtk_print_operation_set_job_name(op, name);
    g_free(name);

    g_signal_connect(op, "begin-print", G_CALLBACK(print_begin), data);
    g_signal_connect(op, "draw-page",   G_CALLBACK(print_draw),  data);
    g_signal_connect(op, "end-print",   G_CALLBACK(print_end),   data);

    GError *error = NULL;
    gtk_print_operation_run(op, GTK_PRINT_OPERATION_ACTION_PRINT_DIALOG,
                             app->window, &error);

    if (error != NULL) {
        set_status(app, error->message);
        g_error_free(error);
    }

    g_object_unref(op);
}
