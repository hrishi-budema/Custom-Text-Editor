/**
 * @file ui_callbacks.h
 * @brief GTK signal callbacks for editor widgets and window actions.
 */
#ifndef UI_CALLBACKS_H
#define UI_CALLBACKS_H

#include "app.h"

/** Draw the custom line-number gutter beside the active text view. */
void draw_line_numbers(GtkDrawingArea *area, cairo_t *cr,
                       int width, int height, gpointer user_data);

/** Queue a gutter redraw after the text view scrolls. */
void on_scroll_changed(GtkAdjustment *adj, gpointer user_data);

/** React to buffer edits by syncing editor state and refreshing derived UI. */
void on_buffer_changed(GtkTextBuffer *buffer, gpointer user_data);
/** Refresh cursor-dependent UI when the insertion mark moves. */
void on_cursor_moved(GtkTextBuffer *buffer, GtkTextIter *location,
                     GtkTextMark *mark, gpointer user_data);

/** Load the next lazy chunk for the current file. */
void on_load_more_clicked(GtkButton *button, gpointer user_data);
/** Start a new blank document. */
void on_new_clicked(GtkButton *button, gpointer user_data);
/** Create a new tab. */
void on_new_tab_clicked(GtkButton *button, gpointer user_data);
/** Undo the most recent change. */
void on_undo_clicked(GtkButton *button, gpointer user_data);
/** Redo the next change in the redo stack. */
void on_redo_clicked(GtkButton *button, gpointer user_data);

/** Jump to the next search match. */
void on_find_next_clicked(GtkButton *button, gpointer user_data);
/** Jump to the previous search match. */
void on_find_prev_clicked(GtkButton *button, gpointer user_data);
/** Replace the active match. */
void on_replace_clicked(GtkButton *button, gpointer user_data);
/** Replace every match in the current file. */
void on_replace_all_clicked(GtkButton *button, gpointer user_data);
/** Treat Enter in the find entry like clicking “next”. */
void on_find_entry_activate(GtkEntry *entry, gpointer user_data);
/** Treat Enter in the replace entry like clicking “replace”. */
void on_replace_entry_activate(GtkEntry *entry, gpointer user_data);
/** Toggle case-sensitive searching. */
void on_case_insensitive_toggled(GtkToggleButton *btn, gpointer user_data);

/** Open a dropped file in the editor. */
gboolean on_file_dropped(GtkDropTarget *target, const GValue *value,
                          gdouble x, gdouble y, gpointer user_data);

/** Handle editor shortcuts and custom key behavior. */
gboolean on_key_pressed(GtkEventControllerKey *controller, guint keyval,
                         guint keycode, GdkModifierType state,
                         gpointer user_data);
/** Intercept window closes so unsaved changes can be handled first. */
gboolean on_window_close_request(GtkWindow *window, gpointer user_data);

#endif
