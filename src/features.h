#ifndef FEATURES_H
#define FEATURES_H

#include "app.h"

void features_init(AppWidgets *app);
void features_free(AppWidgets *app);
void update_dynamic_css(AppWidgets *app);
void apply_zoom(AppWidgets *app, gint delta);
void show_font_dialog(AppWidgets *app);
void toggle_dark_mode(AppWidgets *app, gboolean active);
void toggle_word_wrap(AppWidgets *app, gboolean active);
void toggle_read_only(AppWidgets *app, gboolean active);
void toggle_highlight_line(AppWidgets *app, gboolean active);
void update_current_line_highlight(AppWidgets *app);
void add_recent_file(AppWidgets *app, const gchar *path);
void load_recent_files(AppWidgets *app);
void rebuild_recent_files_menu(AppWidgets *app);
void print_document(AppWidgets *app);

void autosave_set_enabled(AppWidgets *app, gboolean enabled);

#endif
