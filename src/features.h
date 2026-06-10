/**
 * @file features.h
 * @brief Editor features that sit above the core buffer model.
 */
#ifndef FEATURES_H
#define FEATURES_H

#include "app.h"

/** Initialize global editor features and default settings. */
void features_init(AppWidgets *app);
/** Release feature-owned resources during shutdown. */
void features_free(AppWidgets *app);
/** Rebuild the runtime CSS used for the editor text and gutters. */
void update_dynamic_css(AppWidgets *app);
/** Increase or decrease the editor font size by `delta` points. */
void apply_zoom(AppWidgets *app, gint delta);
/** Open the font picker and apply the chosen font to the editor. */
void show_font_dialog(AppWidgets *app);
/** Toggle the light or dark application theme. */
void toggle_dark_mode(AppWidgets *app, gboolean active);
/** Turn word wrapping on or off for every open tab. */
void toggle_word_wrap(AppWidgets *app, gboolean active);
/** Toggle read-only mode for the active editor view. */
void toggle_read_only(AppWidgets *app, gboolean active);
/** Enable or disable the current-line highlight. */
void toggle_highlight_line(AppWidgets *app, gboolean active);
/** Repaint the current-line highlight using the current cursor position. */
void update_current_line_highlight(AppWidgets *app);
/** Put a file at the front of the recent-files list and persist the change. */
void add_recent_file(AppWidgets *app, const gchar *path);
/** Load recent files from the cache directory into memory. */
void load_recent_files(AppWidgets *app);
/** Rebuild the recent-files menu shown in the popover. */
void rebuild_recent_files_menu(AppWidgets *app);
/** Open the print dialog for the active document. */
void print_document(AppWidgets *app);

/** Start or stop periodic autosave. */
void autosave_set_enabled(AppWidgets *app, gboolean enabled);

#endif
