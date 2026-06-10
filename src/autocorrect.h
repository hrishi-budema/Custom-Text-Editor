/**
 * @file autocorrect.h
 * @brief Word-level autocorrect helpers and buffer hooks.
 */
#ifndef AUTOCORRECT_H
#define AUTOCORRECT_H

#include "app.h"

/** Return the replacement for a known misspelling, or `NULL` when none exists. */
const gchar *autocorrect_lookup(const gchar *word);

/** Buffer hook that watches inserted text and schedules word-level autocorrect. */
void autocorrect_on_insert(GtkTextBuffer *buffer, GtkTextIter *location,
                            gchar *text, gint len, gpointer user_data);

/** Cancel any delayed autocorrect work that has not run yet. */
void autocorrect_cancel_pending(AppWidgets *app);

#endif
