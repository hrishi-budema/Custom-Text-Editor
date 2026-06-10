#include <glib.h>

#include <string.h>

#include "../src/history.h"
#include "../src/piece_table.h"

static void test_piece_table_basic_editing(void) {
    PieceTable *table = piece_table_new();
    gchar *text = NULL;

    piece_table_append_original(table, "hello world", strlen("hello world"));
    piece_table_insert(table, 5, ",", 1);
    piece_table_delete(table, 6, 1);

    text = piece_table_build_text(table);

    g_assert_cmpstr(text, ==, "hello,world");
    g_assert_cmpuint(piece_table_length(table), ==, strlen("hello,world"));

    g_free(text);
    piece_table_free(table);
}

static void test_piece_table_bulk_insert_performance(void) {
    PieceTable *table = piece_table_new();
    gchar *text = NULL;
    const guint iterations = 20000;
    gdouble insert_elapsed = 0.0;
    gdouble build_elapsed = 0.0;

    piece_table_append_original(table,
                                "seed line 0000\n",
                                strlen("seed line 0000\n"));

    g_test_timer_start();
    for (guint i = 0; i < iterations; i++) {
        gchar chunk[32];
        gint length = g_snprintf(chunk, sizeof(chunk), "line %05u\n", i);
        piece_table_insert(table, piece_table_length(table), chunk, (gsize)length);
    }
    insert_elapsed = g_test_timer_elapsed();

    g_test_timer_start();
    text = piece_table_build_text(table);
    build_elapsed = g_test_timer_elapsed();

    g_assert_nonnull(text);
    g_assert_cmpuint(piece_table_length(table), ==, strlen(text));

    g_test_message("piece_table appended %u lines in %.6f s", iterations, insert_elapsed);
    g_test_message("piece_table rebuilt %zu bytes in %.6f s", strlen(text), build_elapsed);
    g_test_minimized_result(insert_elapsed, "piece table append benchmark");
    g_test_minimized_result(build_elapsed, "piece table build benchmark");

    g_free(text);
    piece_table_free(table);
}

static void test_history_basic_undo_redo(void) {
    UndoHistory *history = history_new();
    EditRecord *undo = NULL;
    EditRecord *redo = NULL;

    history_push(history, 3, "x", 1, "yz", 2);

    g_assert_true(history_can_undo(history));
    g_assert_false(history_can_redo(history));

    undo = history_pop_undo(history);

    g_assert_nonnull(undo);
    g_assert_cmpuint(undo->offset, ==, 3);
    g_assert_cmpuint(undo->deleted_length, ==, 1);
    g_assert_cmpuint(undo->inserted_length, ==, 2);
    g_assert_cmpmem(undo->deleted_text, undo->deleted_length, "x", 1);
    g_assert_cmpmem(undo->inserted_text, undo->inserted_length, "yz", 2);
    g_assert_false(history_can_undo(history));
    g_assert_true(history_can_redo(history));

    redo = history_pop_redo(history);

    g_assert_nonnull(redo);
    g_assert_cmpuint(redo->offset, ==, 3);
    g_assert_cmpmem(redo->deleted_text, redo->deleted_length, "x", 1);
    g_assert_cmpmem(redo->inserted_text, redo->inserted_length, "yz", 2);

    edit_record_free(undo);
    edit_record_free(redo);
    history_free(history);
}

static void test_history_depth_cap(void) {
    UndoHistory *history = history_new();
    guint undo_count = 0;

    for (guint i = 0; i < HISTORY_MAX_DEPTH + 25; i++) {
        history_push(history, i, NULL, 0, "a", 1);
    }

    while (history_can_undo(history)) {
        EditRecord *record = history_pop_undo(history);
        g_assert_nonnull(record);
        undo_count++;
        edit_record_free(record);
    }

    g_assert_cmpuint(undo_count, ==, HISTORY_MAX_DEPTH);

    history_free(history);
}

static void test_history_push_pop_performance(void) {
    UndoHistory *history = history_new();
    const guint pushes = 50000;
    gdouble push_elapsed = 0.0;
    gdouble undo_elapsed = 0.0;

    g_test_timer_start();
    for (guint i = 0; i < pushes; i++) {
        history_push(history, i, "before", strlen("before"), "after", strlen("after"));
    }
    push_elapsed = g_test_timer_elapsed();

    g_test_timer_start();
    while (history_can_undo(history)) {
        EditRecord *record = history_pop_undo(history);
        edit_record_free(record);
    }
    undo_elapsed = g_test_timer_elapsed();

    g_assert_true(history_can_redo(history));

    g_test_message("history recorded %u edits in %.6f s", pushes, push_elapsed);
    g_test_message("history drained %u undo records in %.6f s", HISTORY_MAX_DEPTH, undo_elapsed);
    g_test_minimized_result(push_elapsed, "history push benchmark");
    g_test_minimized_result(undo_elapsed, "history undo benchmark");

    history_free(history);
}

int main(int argc, char **argv) {
    g_test_init(&argc, &argv, NULL);

    g_test_add_func("/piece-table/basic-editing", test_piece_table_basic_editing);
    g_test_add_func("/piece-table/performance/bulk-insert", test_piece_table_bulk_insert_performance);
    g_test_add_func("/history/basic-undo-redo", test_history_basic_undo_redo);
    g_test_add_func("/history/depth-cap", test_history_depth_cap);
    g_test_add_func("/history/performance/push-pop", test_history_push_pop_performance);

    return g_test_run();
}
