#include <gtk/gtk.h>
#include <string.h>

#ifndef G_APPLICATION_DEFAULT_FLAGS
#define G_APPLICATION_DEFAULT_FLAGS G_APPLICATION_FLAGS_NONE
#endif

enum {
    LAZY_LOAD_LINES_PER_CHUNK = 200
};

typedef enum {
    PENDING_ACTION_NONE,
    PENDING_ACTION_NEW,
    PENDING_ACTION_OPEN,
    PENDING_ACTION_QUIT
} PendingAction;

typedef struct {
    GtkWindow *window;
    GtkTextBuffer *buffer;
    GtkLabel *status_label;
    GtkLabel *file_label;
    GtkWidget *load_more_button;
    GFile *current_file;
    GDataInputStream *lazy_stream;
    gboolean is_modified;
    gboolean ignore_buffer_changes;
    gboolean allow_window_close;
    gsize loaded_line_count;
    PendingAction pending_action;
} AppWidgets;

static void continue_pending_action(AppWidgets *app);
static gboolean save_buffer_to_file(AppWidgets *app, GFile *file);
static gboolean load_next_chunk(AppWidgets *app, gboolean update_status);
static void show_open_dialog(AppWidgets *app);
static void show_save_dialog(AppWidgets *app, const char *title);

static void free_app_widgets(gpointer data) {
    AppWidgets *app = data;

    if (app->lazy_stream != NULL) {
        g_object_unref(app->lazy_stream);
    }

    if (app->current_file != NULL) {
        g_object_unref(app->current_file);
    }

    g_free(app);
}

static void set_status(AppWidgets *app, const char *message) {
    gtk_label_set_text(app->status_label, message);
}

static void set_load_more_available(AppWidgets *app, gboolean available) {
    if (app->load_more_button != NULL) {
        gtk_widget_set_sensitive(app->load_more_button, available);
    }
}

static void clear_lazy_loader(AppWidgets *app) {
    if (app->lazy_stream != NULL) {
        g_object_unref(app->lazy_stream);
        app->lazy_stream = NULL;
    }

    set_load_more_available(app, FALSE);
}

static gchar *get_document_name(AppWidgets *app) {
    gchar *file_name = NULL;

    if (app->current_file != NULL) {
        file_name = g_file_get_basename(app->current_file);
    }

    if (file_name == NULL) {
        file_name = g_strdup("Untitled");
    }

    return file_name;
}

static void update_window_title(AppWidgets *app) {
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

static void set_current_file(AppWidgets *app, GFile *file) {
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

static void set_modified(AppWidgets *app, gboolean modified) {
    if (app->is_modified == modified) {
        return;
    }

    app->is_modified = modified;
    update_window_title(app);
}

static void load_editor_css(GdkDisplay *display) {
    GtkCssProvider *provider = gtk_css_provider_new();
    const gchar *css =
        ".editor-toolbar {"
        "  padding: 6px 8px;"
        "  border-bottom: 1px solid #d0d0d0;"
        "  background: #f3f3f3;"
        "}"
        ".editor-status {"
        "  padding: 4px 8px;"
        "  border-top: 1px solid #d0d0d0;"
        "  background: #f3f3f3;"
        "}"
        "textview,"
        "textview text {"
        "  background: #ffffff;"
        "  color: #000000;"
        "}";

    gtk_css_provider_load_from_data(provider, css, -1);
    gtk_style_context_add_provider_for_display(
        display,
        GTK_STYLE_PROVIDER(provider),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION
    );
    g_object_unref(provider);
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

static void create_new_document(AppWidgets *app) {
    clear_lazy_loader(app);
    app->loaded_line_count = 0;
    replace_buffer_contents(app, "", 0);
    set_current_file(app, NULL);
    set_status(app, "New file.");
}

static void close_application(AppWidgets *app) {
    app->allow_window_close = TRUE;
    gtk_window_destroy(app->window);
}

static void run_or_defer_action(AppWidgets *app, PendingAction action);

static gboolean ensure_full_file_loaded(AppWidgets *app) {
    while (app->lazy_stream != NULL) {
        if (!load_next_chunk(app, FALSE)) {
            return FALSE;
        }
    }

    return TRUE;
}

static void load_file_into_buffer(AppWidgets *app, GFile *file) {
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
    app->lazy_stream = lazy_stream;
    app->loaded_line_count = 0;
    replace_buffer_contents(app, "", 0);
    set_current_file(app, file);
    load_next_chunk(app, TRUE);
}

static gboolean save_buffer_to_file(AppWidgets *app, GFile *file) {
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

static gboolean load_next_chunk(AppWidgets *app, gboolean update_status) {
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
            gchar *message = g_strdup_printf(
                "Loaded %zu lines. Click Load More to continue.",
                app->loaded_line_count
            );
            set_status(app, message);
            g_free(message);
        } else {
            gchar *message = g_strdup_printf(
                "Loaded entire file (%zu lines).",
                app->loaded_line_count
            );
            set_status(app, message);
            g_free(message);
        }
    }

    g_string_free(chunk, TRUE);
    return TRUE;
}

static void continue_pending_action(AppWidgets *app) {
    PendingAction action = app->pending_action;

    app->pending_action = PENDING_ACTION_NONE;

    switch (action) {
    case PENDING_ACTION_NEW:
        create_new_document(app);
        break;
    case PENDING_ACTION_OPEN:
        show_open_dialog(app);
        break;
    case PENDING_ACTION_QUIT:
        close_application(app);
        break;
    case PENDING_ACTION_NONE:
    default:
        break;
    }
}

static void on_unsaved_changes_response(GtkDialog *dialog, gint response, gpointer user_data) {
    AppWidgets *app = user_data;

    gtk_window_destroy(GTK_WINDOW(dialog));
    g_object_unref(dialog);

    if (response == GTK_RESPONSE_ACCEPT) {
        if (app->current_file != NULL) {
            if (save_buffer_to_file(app, app->current_file)) {
                continue_pending_action(app);
            } else {
                app->pending_action = PENDING_ACTION_NONE;
            }
        } else {
            show_save_dialog(app, "Save File");
        }
        return;
    }

    if (response == GTK_RESPONSE_REJECT) {
        continue_pending_action(app);
        return;
    }

    app->pending_action = PENDING_ACTION_NONE;
    set_status(app, "Action cancelled.");
}

static void show_unsaved_changes_dialog(AppWidgets *app, PendingAction action) {
    gchar *file_name = get_document_name(app);
    GtkWidget *dialog = gtk_message_dialog_new(
        app->window,
        GTK_DIALOG_MODAL,
        GTK_MESSAGE_WARNING,
        GTK_BUTTONS_NONE,
        "Save changes to %s before continuing?",
        file_name
    );

    g_object_ref_sink(dialog);
    gtk_message_dialog_format_secondary_text(
        GTK_MESSAGE_DIALOG(dialog),
        "Your unsaved changes will be lost if you continue without saving."
    );
    gtk_dialog_add_button(GTK_DIALOG(dialog), "_Cancel", GTK_RESPONSE_CANCEL);
    gtk_dialog_add_button(GTK_DIALOG(dialog), "_Discard", GTK_RESPONSE_REJECT);
    gtk_dialog_add_button(GTK_DIALOG(dialog), "_Save", GTK_RESPONSE_ACCEPT);
    gtk_dialog_set_default_response(GTK_DIALOG(dialog), GTK_RESPONSE_ACCEPT);
    g_signal_connect(dialog, "response", G_CALLBACK(on_unsaved_changes_response), app);

    app->pending_action = action;
    gtk_window_present(GTK_WINDOW(dialog));
    g_free(file_name);
}

static void run_or_defer_action(AppWidgets *app, PendingAction action) {
    if (app->is_modified) {
        show_unsaved_changes_dialog(app, action);
        return;
    }

    switch (action) {
    case PENDING_ACTION_NEW:
        create_new_document(app);
        break;
    case PENDING_ACTION_OPEN:
        show_open_dialog(app);
        break;
    case PENDING_ACTION_QUIT:
        close_application(app);
        break;
    case PENDING_ACTION_NONE:
    default:
        break;
    }
}

static void on_buffer_changed(GtkTextBuffer *buffer, gpointer user_data) {
    AppWidgets *app = user_data;

    (void)buffer;

    if (app->ignore_buffer_changes) {
        return;
    }

    set_modified(app, TRUE);
}

static void on_open_response(GtkNativeDialog *dialog, gint response, gpointer user_data) {
    AppWidgets *app = user_data;

    if (response == GTK_RESPONSE_ACCEPT) {
        GFile *file = gtk_file_chooser_get_file(GTK_FILE_CHOOSER(dialog));

        if (file != NULL) {
            load_file_into_buffer(app, file);
            g_object_unref(file);
        }
    } else {
        set_status(app, "Open cancelled.");
    }

    g_object_unref(dialog);
}

static void on_save_response(GtkNativeDialog *dialog, gint response, gpointer user_data) {
    AppWidgets *app = user_data;

    if (response == GTK_RESPONSE_ACCEPT) {
        GFile *file = gtk_file_chooser_get_file(GTK_FILE_CHOOSER(dialog));

        if (file != NULL) {
            if (save_buffer_to_file(app, file)) {
                continue_pending_action(app);
            } else {
                app->pending_action = PENDING_ACTION_NONE;
            }
            g_object_unref(file);
        }
    } else {
        app->pending_action = PENDING_ACTION_NONE;
        set_status(app, "Save cancelled.");
    }

    g_object_unref(dialog);
}

static void on_load_more_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    load_next_chunk(user_data, TRUE);
}

static void show_open_dialog(AppWidgets *app) {
    GtkFileChooserNative *dialog = gtk_file_chooser_native_new(
        "Open File",
        app->window,
        GTK_FILE_CHOOSER_ACTION_OPEN,
        "_Open",
        "_Cancel"
    );

    g_signal_connect(dialog, "response", G_CALLBACK(on_open_response), app);
    gtk_native_dialog_show(GTK_NATIVE_DIALOG(dialog));
}

static void show_save_dialog(AppWidgets *app, const char *title) {
    GtkFileChooserNative *dialog = gtk_file_chooser_native_new(
        title,
        app->window,
        GTK_FILE_CHOOSER_ACTION_SAVE,
        "_Save",
        "_Cancel"
    );

    if (app->current_file != NULL) {
        gtk_file_chooser_set_file(GTK_FILE_CHOOSER(dialog), app->current_file, NULL);
    } else {
        gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(dialog), "Untitled.txt");
    }

    g_signal_connect(dialog, "response", G_CALLBACK(on_save_response), app);
    gtk_native_dialog_show(GTK_NATIVE_DIALOG(dialog));
}

static void on_new_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    run_or_defer_action(user_data, PENDING_ACTION_NEW);
}

static void on_open_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    run_or_defer_action(user_data, PENDING_ACTION_OPEN);
}

static void on_save_clicked(GtkButton *button, gpointer user_data) {
    AppWidgets *app = user_data;

    (void)button;

    if (app->current_file != NULL) {
        save_buffer_to_file(app, app->current_file);
    } else {
        show_save_dialog(app, "Save File");
    }
}

static void on_save_as_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    show_save_dialog(user_data, "Save File As");
}

static void on_quit_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    run_or_defer_action(user_data, PENDING_ACTION_QUIT);
}

static gboolean on_key_pressed(GtkEventControllerKey *controller, guint keyval, guint keycode, GdkModifierType state, gpointer user_data) {
    AppWidgets *app = user_data;
    guint lower = gdk_keyval_to_lower(keyval);
    gboolean control_pressed = (state & GDK_CONTROL_MASK) != 0;
    gboolean shift_pressed = (state & GDK_SHIFT_MASK) != 0;

    (void)controller;
    (void)keycode;

    if (!control_pressed) {
        return FALSE;
    }

    switch (lower) {
    case GDK_KEY_n:
        run_or_defer_action(app, PENDING_ACTION_NEW);
        return TRUE;
    case GDK_KEY_o:
        run_or_defer_action(app, PENDING_ACTION_OPEN);
        return TRUE;
    case GDK_KEY_q:
        run_or_defer_action(app, PENDING_ACTION_QUIT);
        return TRUE;
    case GDK_KEY_s:
        if (shift_pressed) {
            show_save_dialog(app, "Save File As");
        } else if (app->current_file != NULL) {
            save_buffer_to_file(app, app->current_file);
        } else {
            show_save_dialog(app, "Save File");
        }
        return TRUE;
    default:
        return FALSE;
    }
}

static gboolean on_window_close_request(GtkWindow *window, gpointer user_data) {
    AppWidgets *app = user_data;

    (void)window;

    if (app->allow_window_close || !app->is_modified) {
        return FALSE;
    }

    show_unsaved_changes_dialog(app, PENDING_ACTION_QUIT);
    return TRUE;
}

static void activate(GtkApplication *application, gpointer user_data) {
    (void)user_data;

    GtkWidget *window = gtk_application_window_new(application);
    gtk_window_set_default_size(GTK_WINDOW(window), 900, 600);

    load_editor_css(gtk_widget_get_display(window));

    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

    GtkWidget *toolbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *separator = gtk_separator_new(GTK_ORIENTATION_VERTICAL);
    GtkWidget *new_button = gtk_button_new_with_label("New");
    GtkWidget *open_button = gtk_button_new_with_label("Open");
    GtkWidget *save_button = gtk_button_new_with_label("Save");
    GtkWidget *save_as_button = gtk_button_new_with_label("Save As");
    GtkWidget *load_more_button = gtk_button_new_with_label("Load More");
    GtkWidget *quit_button = gtk_button_new_with_label("Quit");
    GtkWidget *file_label = gtk_label_new("Untitled");
    gtk_widget_add_css_class(toolbar, "editor-toolbar");
    gtk_label_set_xalign(GTK_LABEL(file_label), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(file_label), PANGO_ELLIPSIZE_END);
    gtk_widget_set_hexpand(file_label, TRUE);
    gtk_box_append(GTK_BOX(toolbar), new_button);
    gtk_box_append(GTK_BOX(toolbar), open_button);
    gtk_box_append(GTK_BOX(toolbar), save_button);
    gtk_box_append(GTK_BOX(toolbar), save_as_button);
    gtk_box_append(GTK_BOX(toolbar), load_more_button);
    gtk_box_append(GTK_BOX(toolbar), separator);
    gtk_box_append(GTK_BOX(toolbar), file_label);
    gtk_box_append(GTK_BOX(toolbar), gtk_separator_new(GTK_ORIENTATION_VERTICAL));
    gtk_box_append(GTK_BOX(toolbar), quit_button);

    GtkWidget *scroller = gtk_scrolled_window_new();
    gtk_widget_set_vexpand(scroller, TRUE);
    gtk_scrolled_window_set_has_frame(GTK_SCROLLED_WINDOW(scroller), FALSE);

    GtkWidget *text_view = gtk_text_view_new();
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(text_view), GTK_WRAP_NONE);
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(text_view), TRUE);
    gtk_text_view_set_left_margin(GTK_TEXT_VIEW(text_view), 10);
    gtk_text_view_set_right_margin(GTK_TEXT_VIEW(text_view), 10);
    gtk_text_view_set_top_margin(GTK_TEXT_VIEW(text_view), 10);
    gtk_text_view_set_bottom_margin(GTK_TEXT_VIEW(text_view), 10);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller), text_view);

    GtkWidget *status_label = gtk_label_new("Ready.");
    GtkWidget *status_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(status_bar, "editor-status");
    gtk_label_set_xalign(GTK_LABEL(status_label), 0.0f);
    gtk_box_append(GTK_BOX(status_bar), status_label);

    gtk_box_append(GTK_BOX(root), toolbar);
    gtk_box_append(GTK_BOX(root), scroller);
    gtk_box_append(GTK_BOX(root), status_bar);
    gtk_window_set_child(GTK_WINDOW(window), root);

    AppWidgets *app = g_new0(AppWidgets, 1);
    app->window = GTK_WINDOW(window);
    app->buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(text_view));
    app->status_label = GTK_LABEL(status_label);
    app->file_label = GTK_LABEL(file_label);
    app->load_more_button = load_more_button;
    set_load_more_available(app, FALSE);
    update_window_title(app);

    GtkEventController *key_controller = gtk_event_controller_key_new();
    gtk_widget_add_controller(window, key_controller);

    g_signal_connect(app->buffer, "changed", G_CALLBACK(on_buffer_changed), app);
    g_signal_connect(new_button, "clicked", G_CALLBACK(on_new_clicked), app);
    g_signal_connect(open_button, "clicked", G_CALLBACK(on_open_clicked), app);
    g_signal_connect(save_button, "clicked", G_CALLBACK(on_save_clicked), app);
    g_signal_connect(save_as_button, "clicked", G_CALLBACK(on_save_as_clicked), app);
    g_signal_connect(load_more_button, "clicked", G_CALLBACK(on_load_more_clicked), app);
    g_signal_connect(quit_button, "clicked", G_CALLBACK(on_quit_clicked), app);
    g_signal_connect(key_controller, "key-pressed", G_CALLBACK(on_key_pressed), app);
    g_signal_connect(window, "close-request", G_CALLBACK(on_window_close_request), app);
    g_object_set_data_full(G_OBJECT(window), "app-widgets", app, free_app_widgets);

    gtk_window_present(GTK_WINDOW(window));
}

int main(int argc, char **argv) {
    GtkApplication *application = gtk_application_new("com.customtexteditor.app", G_APPLICATION_DEFAULT_FLAGS);
    int status;

    g_signal_connect(application, "activate", G_CALLBACK(activate), NULL);
    status = g_application_run(G_APPLICATION(application), argc, argv);
    g_object_unref(application);

    return status;
}
