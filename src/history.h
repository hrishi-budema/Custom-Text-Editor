/**
 * @file history.h
 * @brief Undo and redo storage for editor edits.
 */
#ifndef HISTORY_H
#define HISTORY_H

#include <glib.h>

enum {
    /** Maximum number of undo entries stored for one session. */
    HISTORY_MAX_DEPTH = 500
};

/** One edit operation recorded for undo and redo. */
typedef struct {
    gsize offset;
    gchar *deleted_text;
    gsize deleted_length;
    gchar *inserted_text;
    gsize inserted_length;
} EditRecord;

/** Opaque handle for the undo/redo history queues. */
typedef struct _UndoHistory UndoHistory;

/** Create an empty undo/redo history store. */
UndoHistory *history_new(void);
/** Free the history store and every recorded edit. */
void history_free(UndoHistory *history);
/** Drop every undo and redo entry currently stored. */
void history_clear(UndoHistory *history);

/**
 * Record one edit in the undo history.
 * The history owns copied snapshots of the deleted and inserted text.
 */
void history_push(UndoHistory *history, gsize offset,
                  const gchar *deleted_text, gsize deleted_length,
                  const gchar *inserted_text, gsize inserted_length);

/** Return whether an undo operation is currently available. */
gboolean history_can_undo(const UndoHistory *history);
/** Return whether a redo operation is currently available. */
gboolean history_can_redo(const UndoHistory *history);

/** Pop the next undo record and transfer ownership to the caller. */
EditRecord *history_pop_undo(UndoHistory *history);
/** Pop the next redo record and transfer ownership to the caller. */
EditRecord *history_pop_redo(UndoHistory *history);

/** Free an edit record returned from the history layer. */
void edit_record_free(EditRecord *record);

#endif
