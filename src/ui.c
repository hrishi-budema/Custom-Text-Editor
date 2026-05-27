#include "app.h"
#include "piece_table.h"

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
        ".window-control {"
        "  min-width: 28px;"
        "  padding-left: 8px;"
        "  padding-right: 8px;"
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

static void on_buffer_changed(GtkTextBuffer *buffer, gpointer user_data) {
    AppWidgets *app = user_data;

    (void)buffer;

    if (app->ignore_buffer_changes) {
        return;
    }

    sync_piece_table_with_buffer(app);
    set_modified(app, TRUE);
}

static void on_load_more_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    load_next_chunk(user_data, TRUE);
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

static void on_minimize_clicked(GtkButton *button, gpointer user_data) {
    AppWidgets *app = user_data;

    (void)button;
    gtk_window_minimize(app->window);
}

static void on_maximize_clicked(GtkButton *button, gpointer user_data) {
    AppWidgets *app = user_data;

    (void)button;

    if (gtk_window_is_maximized(app->window)) {
        gtk_window_unmaximize(app->window);
    } else {
        gtk_window_maximize(app->window);
    }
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

void activate(GtkApplication *application, gpointer user_data) {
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
    GtkWidget *minimize_button = gtk_button_new_from_icon_name("window-minimize-symbolic");
    GtkWidget *maximize_button = gtk_button_new_from_icon_name("window-maximize-symbolic");
    GtkWidget *quit_button = gtk_button_new_with_label("Quit");
    GtkWidget *file_label = gtk_label_new("Untitled");
    gtk_widget_add_css_class(toolbar, "editor-toolbar");
    gtk_widget_add_css_class(minimize_button, "window-control");
    gtk_widget_add_css_class(maximize_button, "window-control");
    gtk_widget_set_tooltip_text(minimize_button, "Minimize window");
    gtk_widget_set_tooltip_text(maximize_button, "Maximize or restore window");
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
    gtk_box_append(GTK_BOX(toolbar), minimize_button);
    gtk_box_append(GTK_BOX(toolbar), maximize_button);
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
    app->piece_table = piece_table_new();
    app->rendered_text_cache = g_string_new(NULL);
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
    g_signal_connect(minimize_button, "clicked", G_CALLBACK(on_minimize_clicked), app);
    g_signal_connect(maximize_button, "clicked", G_CALLBACK(on_maximize_clicked), app);
    g_signal_connect(quit_button, "clicked", G_CALLBACK(on_quit_clicked), app);
    g_signal_connect(key_controller, "key-pressed", G_CALLBACK(on_key_pressed), app);
    g_signal_connect(window, "close-request", G_CALLBACK(on_window_close_request), app);
    g_object_set_data_full(G_OBJECT(window), "app-widgets", app, free_app_widgets);

    gtk_window_present(GTK_WINDOW(window));
}
