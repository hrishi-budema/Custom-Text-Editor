#include "history.h"

#include <string.h>

struct _UndoHistory {
    GQueue *undo_stack;
    GQueue *redo_stack;
};

static EditRecord *edit_record_new(gsize offset,
                                   const gchar *deleted_text, gsize deleted_length,
                                   const gchar *inserted_text, gsize inserted_length) {
    EditRecord *record = g_new0(EditRecord, 1);

    record->offset = offset;
    record->deleted_length = deleted_length;
    record->inserted_length = inserted_length;

    if (deleted_length > 0 && deleted_text != NULL) {
        record->deleted_text = g_memdup2(deleted_text, deleted_length);
    }

    if (inserted_length > 0 && inserted_text != NULL) {
        record->inserted_text = g_memdup2(inserted_text, inserted_length);
    }

    return record;
}

static EditRecord *edit_record_copy(const EditRecord *src) {
    return edit_record_new(src->offset,
                           src->deleted_text, src->deleted_length,
                           src->inserted_text, src->inserted_length);
}

void edit_record_free(EditRecord *record) {
    if (record == NULL) {
        return;
    }

    g_free(record->deleted_text);
    g_free(record->inserted_text);
    g_free(record);
}

static void free_queue(GQueue *queue) {
    GList *node = queue->head;

    while (node != NULL) {
        edit_record_free(node->data);
        node = node->next;
    }

    g_queue_clear(queue);
}

UndoHistory *history_new(void) {
    UndoHistory *history = g_new0(UndoHistory, 1);

    history->undo_stack = g_queue_new();
    history->redo_stack = g_queue_new();

    return history;
}

void history_free(UndoHistory *history) {
    if (history == NULL) {
        return;
    }

    free_queue(history->undo_stack);
    free_queue(history->redo_stack);
    g_queue_free(history->undo_stack);
    g_queue_free(history->redo_stack);
    g_free(history);
}

void history_clear(UndoHistory *history) {
    free_queue(history->undo_stack);
    free_queue(history->redo_stack);
}

void history_push(UndoHistory *history, gsize offset,
                  const gchar *deleted_text, gsize deleted_length,
                  const gchar *inserted_text, gsize inserted_length) {
    EditRecord *record = NULL;

    if (deleted_length == 0 && inserted_length == 0) {
        return;
    }

    free_queue(history->redo_stack);

    record = edit_record_new(offset, deleted_text, deleted_length,
                             inserted_text, inserted_length);
    g_queue_push_head(history->undo_stack, record);

    while ((guint)g_queue_get_length(history->undo_stack) > HISTORY_MAX_DEPTH) {
        EditRecord *old = g_queue_pop_tail(history->undo_stack);
        edit_record_free(old);
    }
}

gboolean history_can_undo(const UndoHistory *history) {
    return !g_queue_is_empty(history->undo_stack);
}

gboolean history_can_redo(const UndoHistory *history) {
    return !g_queue_is_empty(history->redo_stack);
}

EditRecord *history_pop_undo(UndoHistory *history) {
    EditRecord *record = g_queue_pop_head(history->undo_stack);

    if (record == NULL) {
        return NULL;
    }

    g_queue_push_head(history->redo_stack, edit_record_copy(record));

    return record;
}

EditRecord *history_pop_redo(UndoHistory *history) {
    EditRecord *record = g_queue_pop_head(history->redo_stack);

    if (record == NULL) {
        return NULL;
    }

    g_queue_push_head(history->undo_stack, edit_record_copy(record));

    return record;
}
