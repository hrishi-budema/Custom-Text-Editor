#ifndef HISTORY_H
#define HISTORY_H

#include <glib.h>

enum {
    HISTORY_MAX_DEPTH = 500
};

typedef struct {
    gsize offset;
    gchar *deleted_text;
    gsize deleted_length;
    gchar *inserted_text;
    gsize inserted_length;
} EditRecord;

typedef struct _UndoHistory UndoHistory;

UndoHistory *history_new(void);
void history_free(UndoHistory *history);
void history_clear(UndoHistory *history);

void history_push(UndoHistory *history, gsize offset,
                  const gchar *deleted_text, gsize deleted_length,
                  const gchar *inserted_text, gsize inserted_length);

gboolean history_can_undo(const UndoHistory *history);
gboolean history_can_redo(const UndoHistory *history);

EditRecord *history_pop_undo(UndoHistory *history);
EditRecord *history_pop_redo(UndoHistory *history);

void edit_record_free(EditRecord *record);

#endif
