#include "app.h"

int main(int argc, char **argv) {
    GtkApplication *application = gtk_application_new("com.customtexteditor.app", G_APPLICATION_DEFAULT_FLAGS);
    int status;

    g_signal_connect(application, "activate", G_CALLBACK(activate), NULL);
    status = g_application_run(G_APPLICATION(application), argc, argv);
    g_object_unref(application);

    return status;
}
