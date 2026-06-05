/**
 * @file autocorrect.h
 * @brief Word-level autocorrect helpers and buffer hooks.
 */
#ifndef AUTOCORRECT_H
#define AUTOCORRECT_H

#include "app.h"

const gchar *autocorrect_lookup(const gchar *word);

void autocorrect_on_insert(GtkTextBuffer *buffer, GtkTextIter *location,
                            gchar *text, gint len, gpointer user_data);

void autocorrect_cancel_pending(AppWidgets *app);

#endif
