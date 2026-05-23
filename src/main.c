#include <gtk/gtk.h>
#include <string.h>

#ifndef G_APPLICATION_DEFAULT_FLAGS
#define G_APPLICATION_DEFAULT_FLAGS G_APPLICATION_FLAGS_NONE
#endif

typedef struct {
    GtkWindow *window;
    GtkTextBuffer *buffer;
    GtkLabel *status_label;
    GtkLabel *file_label;
    GFile *current_file;
} AppWidgets;

static void free_app_widgets(gpointer data) {
    AppWidgets *app = data;

    if (app->current_file != NULL) {
        g_object_unref(app->current_file);
    }

    g_free(app);
}

static void set_status(AppWidgets *app, const char *message) {
    gtk_label_set_text(app->status_label, message);
}

static void update_window_title(AppWidgets *app) {
    gchar *file_name = NULL;
    gchar *title = NULL;

    if (app->current_file != NULL) {
        file_name = g_file_get_basename(app->current_file);
    }

    if (file_name == NULL) {
        file_name = g_strdup("Untitled");
    }

    title = g_strdup_printf("%s - Custom Text Editor", file_name);
    gtk_window_set_title(app->window, title);
    gtk_label_set_text(app->file_label, file_name);

    g_free(title);
    g_free(file_name);
}

static void set_current_file(AppWidgets *app, GFile *file) {
    if (app->current_file != NULL) {
        g_object_unref(app->current_file);
    }

    app->current_file = file != NULL ? g_object_ref(file) : NULL;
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

static void load_file_into_buffer(AppWidgets *app, GFile *file) {
    gchar *contents = NULL;
    gsize length = 0;
    GError *error = NULL;

    if (!g_file_load_contents(file, NULL, &contents, &length, NULL, &error)) {
        set_status(app, error->message);
        g_clear_error(&error);
        return;
    }

    gtk_text_buffer_set_text(app->buffer, contents, (gint)length);
    set_current_file(app, file);
    set_status(app, "File loaded.");

    g_free(contents);
}

static void save_buffer_to_file(AppWidgets *app, GFile *file) {
    GtkTextIter start;
    GtkTextIter end;
    gchar *contents = NULL;
    GError *error = NULL;

    gtk_text_buffer_get_bounds(app->buffer, &start, &end);
    contents = gtk_text_buffer_get_text(app->buffer, &start, &end, FALSE);

    if (!g_file_replace_contents(file, contents, strlen(contents), NULL, FALSE, G_FILE_CREATE_NONE, NULL, NULL, &error)) {
        set_status(app, error->message);
        g_clear_error(&error);
        g_free(contents);
        return;
    }

    set_current_file(app, file);
    set_status(app, "File saved.");

    g_free(contents);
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
        set_status(app, "Read cancelled.");
    }

    g_object_unref(dialog);
}

static void on_save_response(GtkNativeDialog *dialog, gint response, gpointer user_data) {
    AppWidgets *app = user_data;

    if (response == GTK_RESPONSE_ACCEPT) {
        GFile *file = gtk_file_chooser_get_file(GTK_FILE_CHOOSER(dialog));

        if (file != NULL) {
            save_buffer_to_file(app, file);
            g_object_unref(file);
        }
    } else {
        set_status(app, "Write cancelled.");
    }

    g_object_unref(dialog);
}

static void on_read_clicked(GtkButton *button, gpointer user_data) {
    (void)button;

    AppWidgets *app = user_data;
    GtkFileChooserNative *dialog = gtk_file_chooser_native_new(
        "Read File",
        app->window,
        GTK_FILE_CHOOSER_ACTION_OPEN,
        "_Read",
        "_Cancel"
    );

    g_signal_connect(dialog, "response", G_CALLBACK(on_open_response), app);
    gtk_native_dialog_show(GTK_NATIVE_DIALOG(dialog));
}

static void on_write_clicked(GtkButton *button, gpointer user_data) {
    (void)button;

    AppWidgets *app = user_data;
    GtkFileChooserNative *dialog = gtk_file_chooser_native_new(
        "Write File",
        app->window,
        GTK_FILE_CHOOSER_ACTION_SAVE,
        "_Write",
        "_Cancel"
    );

    gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(dialog), TRUE);

    if (app->current_file != NULL) {
        gtk_file_chooser_set_file(GTK_FILE_CHOOSER(dialog), app->current_file, NULL);
    } else {
        gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(dialog), "Untitled.txt");
    }

    g_signal_connect(dialog, "response", G_CALLBACK(on_save_response), app);
    gtk_native_dialog_show(GTK_NATIVE_DIALOG(dialog));
}

static void activate(GtkApplication *application, gpointer user_data) {
    (void)user_data;

    GtkWidget *window = gtk_application_window_new(application);
    gtk_window_set_default_size(GTK_WINDOW(window), 900, 600);

    load_editor_css(gtk_widget_get_display(window));

    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

    GtkWidget *toolbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *separator = gtk_separator_new(GTK_ORIENTATION_VERTICAL);
    GtkWidget *read_button = gtk_button_new_with_label("Read");
    GtkWidget *write_button = gtk_button_new_with_label("Write");
    GtkWidget *file_label = gtk_label_new("Untitled");
    gtk_widget_add_css_class(toolbar, "editor-toolbar");
    gtk_label_set_xalign(GTK_LABEL(file_label), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(file_label), PANGO_ELLIPSIZE_END);
    gtk_widget_set_hexpand(file_label, TRUE);
    gtk_box_append(GTK_BOX(toolbar), read_button);
    gtk_box_append(GTK_BOX(toolbar), write_button);
    gtk_box_append(GTK_BOX(toolbar), separator);
    gtk_box_append(GTK_BOX(toolbar), file_label);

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
    update_window_title(app);

    g_signal_connect(read_button, "clicked", G_CALLBACK(on_read_clicked), app);
    g_signal_connect(write_button, "clicked", G_CALLBACK(on_write_clicked), app);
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
