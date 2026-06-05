/**
 * @file ui_callbacks.h
 * @brief GTK signal callbacks for editor widgets and window actions.
 */
#ifndef UI_CALLBACKS_H
#define UI_CALLBACKS_H

#include "app.h"

/* Line-number gutter */
void draw_line_numbers(GtkDrawingArea *area, cairo_t *cr,
                       int width, int height, gpointer user_data);

/* Scroll sync (legacy, kept for compatibility) */
void on_scroll_changed(GtkAdjustment *adj, gpointer user_data);

/* Buffer / cursor */
void on_buffer_changed(GtkTextBuffer *buffer, gpointer user_data);
void on_cursor_moved(GtkTextBuffer *buffer, GtkTextIter *location,
                     GtkTextMark *mark, gpointer user_data);

/* Toolbar */
void on_load_more_clicked(GtkButton *button, gpointer user_data);
void on_new_clicked(GtkButton *button, gpointer user_data);
void on_new_tab_clicked(GtkButton *button, gpointer user_data);
void on_undo_clicked(GtkButton *button, gpointer user_data);
void on_redo_clicked(GtkButton *button, gpointer user_data);

/* Find / replace */
void on_find_next_clicked(GtkButton *button, gpointer user_data);
void on_find_prev_clicked(GtkButton *button, gpointer user_data);
void on_replace_clicked(GtkButton *button, gpointer user_data);
void on_replace_all_clicked(GtkButton *button, gpointer user_data);
void on_find_entry_activate(GtkEntry *entry, gpointer user_data);
void on_replace_entry_activate(GtkEntry *entry, gpointer user_data);
void on_case_insensitive_toggled(GtkToggleButton *btn, gpointer user_data);

/* Drag and drop */
gboolean on_file_dropped(GtkDropTarget *target, const GValue *value,
                          gdouble x, gdouble y, gpointer user_data);

/* Keyboard / window */
gboolean on_key_pressed(GtkEventControllerKey *controller, guint keyval,
                         guint keycode, GdkModifierType state,
                         gpointer user_data);
gboolean on_window_close_request(GtkWindow *window, gpointer user_data);

#endif
