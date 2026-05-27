#include "app.h"
#include "piece_table.h"

static void load_editor_css(GdkDisplay *display) {
    GtkCssProvider *provider = gtk_css_provider_new();
    const gchar *css =
        ".editor-status {"
        "  padding: 4px 8px;"
        "  border-top: 1px solid #d0d0d0;"
        "  background: #f3f3f3;"
        "}"
        ".editor-menu button {"
        "  font-size: 0.9em;"
        "  padding-top: 3px;"
        "  padding-bottom: 3px;"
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

static void popdown_menu_button_popover(GtkButton *button) {
    GtkWidget *popover = g_object_get_data(G_OBJECT(button), "menu-popover");

    if (popover != NULL) {
        gtk_popover_popdown(GTK_POPOVER(popover));
    }
}

static void on_menu_open_clicked(GtkButton *button, gpointer user_data) {
    popdown_menu_button_popover(button);
    run_or_defer_action(user_data, PENDING_ACTION_OPEN);
}

static void on_menu_save_clicked(GtkButton *button, gpointer user_data) {
    AppWidgets *app = user_data;

    popdown_menu_button_popover(button);

    if (app->current_file != NULL) {
        save_buffer_to_file(app, app->current_file);
    } else {
        show_save_dialog(app, "Save File");
    }
}

static void on_menu_save_as_clicked(GtkButton *button, gpointer user_data) {
    popdown_menu_button_popover(button);
    show_save_dialog(user_data, "Save File As");
}

static void on_menu_quit_clicked(GtkButton *button, gpointer user_data) {
    popdown_menu_button_popover(button);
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

void activate(GtkApplication *application, gpointer user_data) {
    (void)user_data;

    GtkWidget *window = gtk_application_window_new(application);
    gtk_window_set_default_size(GTK_WINDOW(window), 900, 600);

    GtkWidget *file_label = gtk_label_new("Untitled");
    GtkWidget *title_bar = gtk_header_bar_new();
    gtk_label_set_ellipsize(GTK_LABEL(file_label), PANGO_ELLIPSIZE_END);
    gtk_widget_set_hexpand(file_label, TRUE);
    gtk_header_bar_set_title_widget(GTK_HEADER_BAR(title_bar), file_label);
    gtk_header_bar_set_show_title_buttons(GTK_HEADER_BAR(title_bar), TRUE);
    gtk_header_bar_set_decoration_layout(GTK_HEADER_BAR(title_bar), ":minimize,maximize,close");
    gtk_window_set_titlebar(GTK_WINDOW(window), title_bar);

    load_editor_css(gtk_widget_get_display(window));

    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

    GtkWidget *new_button = gtk_button_new_from_icon_name("document-new-symbolic");
    GtkWidget *open_button = gtk_button_new_with_label("Open");
    GtkWidget *save_button = gtk_button_new_with_label("Save");
    GtkWidget *load_more_button = gtk_button_new_with_label("Load More");
    GtkWidget *menu_button = gtk_menu_button_new();
    GtkWidget *menu_popover = gtk_popover_new();
    GtkWidget *menu_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GtkWidget *save_as_button = gtk_button_new_with_label("Save As");
    GtkWidget *quit_button = gtk_button_new_with_label("Quit");

    gtk_widget_add_css_class(new_button, "flat");
    gtk_widget_add_css_class(menu_button, "flat");
    gtk_widget_add_css_class(menu_box, "editor-menu");
    gtk_widget_set_tooltip_text(new_button, "New file");
    gtk_widget_set_tooltip_text(load_more_button, "Load more of the current file");
    gtk_widget_set_tooltip_text(menu_button, "More options");
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(menu_button), "open-menu-symbolic");
    gtk_popover_set_child(GTK_POPOVER(menu_popover), menu_box);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(menu_button), menu_popover);
    gtk_box_append(GTK_BOX(menu_box), open_button);
    gtk_box_append(GTK_BOX(menu_box), save_button);
    gtk_box_append(GTK_BOX(menu_box), save_as_button);
    gtk_box_append(GTK_BOX(menu_box), quit_button);
    g_object_set_data(G_OBJECT(open_button), "menu-popover", menu_popover);
    g_object_set_data(G_OBJECT(save_button), "menu-popover", menu_popover);
    g_object_set_data(G_OBJECT(save_as_button), "menu-popover", menu_popover);
    g_object_set_data(G_OBJECT(quit_button), "menu-popover", menu_popover);

    gtk_header_bar_pack_start(GTK_HEADER_BAR(title_bar), new_button);
    gtk_header_bar_pack_end(GTK_HEADER_BAR(title_bar), menu_button);
    gtk_header_bar_pack_end(GTK_HEADER_BAR(title_bar), load_more_button);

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
    g_signal_connect(open_button, "clicked", G_CALLBACK(on_menu_open_clicked), app);
    g_signal_connect(save_button, "clicked", G_CALLBACK(on_menu_save_clicked), app);
    g_signal_connect(save_as_button, "clicked", G_CALLBACK(on_menu_save_as_clicked), app);
    g_signal_connect(load_more_button, "clicked", G_CALLBACK(on_load_more_clicked), app);
    g_signal_connect(quit_button, "clicked", G_CALLBACK(on_menu_quit_clicked), app);
    g_signal_connect(key_controller, "key-pressed", G_CALLBACK(on_key_pressed), app);
    g_signal_connect(window, "close-request", G_CALLBACK(on_window_close_request), app);
    g_object_set_data_full(G_OBJECT(window), "app-widgets", app, free_app_widgets);

    gtk_window_present(GTK_WINDOW(window));
}
