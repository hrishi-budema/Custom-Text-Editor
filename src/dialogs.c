#include "app.h"

static void on_unsaved_changes_response(GtkDialog *dialog, gint response, gpointer user_data) {
    AppWidgets *app = user_data;

    gtk_window_destroy(GTK_WINDOW(dialog));
    g_object_unref(dialog);

    if (response == GTK_RESPONSE_ACCEPT) {
        if (app->current_file != NULL) {
            if (save_buffer_to_file_path(app, app->current_file)) {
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

static void on_open_response(GtkNativeDialog *dialog, gint response, gpointer user_data) {
    AppWidgets *app = user_data;

    if (response == GTK_RESPONSE_ACCEPT) {
        GFile *file = gtk_file_chooser_get_file(GTK_FILE_CHOOSER(dialog));

        if (file != NULL) {
            gchar *path = g_file_get_path(file);
            if (path != NULL) {
                load_file_into_buffer_path(app, path);
                g_free(path);
            }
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
            gchar *path = g_file_get_path(file);
            if (path != NULL) {
                if (save_buffer_to_file_path(app, path)) {
                    continue_pending_action(app);
                } else {
                    app->pending_action = PENDING_ACTION_NONE;
                }
                g_free(path);
            }
            g_object_unref(file);
        }
    } else {
        app->pending_action = PENDING_ACTION_NONE;
        set_status(app, "Save cancelled.");
    }

    g_object_unref(dialog);
}

void continue_pending_action(AppWidgets *app) {
    PendingAction action = app->pending_action;

    app->pending_action = PENDING_ACTION_NONE;

    switch (action) {
    case PENDING_ACTION_NEW:
        create_new_document(app);
        break;
    case PENDING_ACTION_OPEN:
        show_open_dialog(app);
        break;
    case PENDING_ACTION_OPEN_RECENT:
        if (app->pending_recent_file != NULL) {
            load_file_into_buffer_path(app, app->pending_recent_file);
            g_free(app->pending_recent_file);
            app->pending_recent_file = NULL;
        }
        break;
    case PENDING_ACTION_QUIT:
        close_application(app);
        break;
    case PENDING_ACTION_NONE:
    default:
        break;
    }
}

void show_open_dialog(AppWidgets *app) {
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

void show_save_dialog(AppWidgets *app, const char *title) {
    GtkFileChooserNative *dialog = gtk_file_chooser_native_new(
        title,
        app->window,
        GTK_FILE_CHOOSER_ACTION_SAVE,
        "_Save",
        "_Cancel"
    );

    if (app->current_file != NULL) {
        GFile *f = g_file_new_for_path(app->current_file);
        gtk_file_chooser_set_file(GTK_FILE_CHOOSER(dialog), f, NULL);
        g_object_unref(f);
    } else {
        gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(dialog), "Untitled.txt");
    }

    g_signal_connect(dialog, "response", G_CALLBACK(on_save_response), app);
    gtk_native_dialog_show(GTK_NATIVE_DIALOG(dialog));
}

void run_or_defer_action(AppWidgets *app, PendingAction action) {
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
    case PENDING_ACTION_OPEN_RECENT:
        if (app->pending_recent_file != NULL) {
            load_file_into_buffer_path(app, app->pending_recent_file);
            g_free(app->pending_recent_file);
            app->pending_recent_file = NULL;
        }
        break;
    case PENDING_ACTION_QUIT:
        close_application(app);
        break;
    case PENDING_ACTION_NONE:
    default:
        break;
    }
}

void show_unsaved_changes_dialog(AppWidgets *app, PendingAction action) {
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
