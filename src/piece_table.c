#include "piece_table.h"

struct _PieceTable {
    GString *original_buffer;
    GString *add_buffer;
    GArray *pieces;
    gsize length;
};

static void append_piece_merged(GArray *pieces, Piece piece) {
    if (piece.length == 0) {
        return;
    }

    if (pieces->len > 0) {
        Piece *last = &g_array_index(pieces, Piece, pieces->len - 1);

        if (last->source == piece.source && last->start + last->length == piece.start) {
            last->length += piece.length;
            return;
        }
    }

    g_array_append_val(pieces, piece);
}

static void replace_piece_array(PieceTable *table, GArray *replacement) {
    g_array_free(table->pieces, TRUE);
    table->pieces = replacement;
}

static void merge_adjacent_pieces(PieceTable *table) {
    GArray *merged = g_array_sized_new(FALSE, FALSE, sizeof(Piece), table->pieces->len);

    for (guint i = 0; i < table->pieces->len; i++) {
        Piece piece = g_array_index(table->pieces, Piece, i);
        append_piece_merged(merged, piece);
    }

    replace_piece_array(table, merged);
}

PieceTable *piece_table_new(void) {
    PieceTable *table = g_new0(PieceTable, 1);

    table->original_buffer = g_string_new(NULL);
    table->add_buffer = g_string_new(NULL);
    table->pieces = g_array_new(FALSE, FALSE, sizeof(Piece));

    return table;
}

void piece_table_free(PieceTable *table) {
    if (table == NULL) {
        return;
    }

    g_string_free(table->original_buffer, TRUE);
    g_string_free(table->add_buffer, TRUE);
    g_array_free(table->pieces, TRUE);
    g_free(table);
}

void piece_table_clear(PieceTable *table) {
    g_string_set_size(table->original_buffer, 0);
    g_string_set_size(table->add_buffer, 0);
    g_array_set_size(table->pieces, 0);
    table->length = 0;
}

void piece_table_append_original(PieceTable *table, const gchar *text, gsize length) {
    if (length == 0) {
        return;
    }

    Piece piece = {
        .source = PIECE_SOURCE_ORIGINAL,
        .start = table->original_buffer->len,
        .length = length
    };

    g_string_append_len(table->original_buffer, text, length);
    append_piece_merged(table->pieces, piece);
    table->length += length;
}

void piece_table_insert(PieceTable *table, gsize offset, const gchar *text, gsize length) {
    GArray *rebuilt = NULL;
    Piece inserted_piece;
    gboolean inserted = FALSE;
    gsize current_offset = 0;

    if (length == 0) {
        return;
    }

    if (offset > table->length) {
        offset = table->length;
    }

    inserted_piece.source = PIECE_SOURCE_ADD;
    inserted_piece.start = table->add_buffer->len;
    inserted_piece.length = length;

    g_string_append_len(table->add_buffer, text, length);
    rebuilt = g_array_sized_new(FALSE, FALSE, sizeof(Piece), table->pieces->len + 2);

    for (guint i = 0; i < table->pieces->len; i++) {
        Piece piece = g_array_index(table->pieces, Piece, i);
        gsize piece_end = current_offset + piece.length;

        if (!inserted && offset == current_offset) {
            append_piece_merged(rebuilt, inserted_piece);
            inserted = TRUE;
        }

        if (!inserted && offset > current_offset && offset < piece_end) {
            gsize left_length = offset - current_offset;
            Piece left_piece = piece;
            Piece right_piece = piece;

            left_piece.length = left_length;
            right_piece.start += left_length;
            right_piece.length -= left_length;

            append_piece_merged(rebuilt, left_piece);
            append_piece_merged(rebuilt, inserted_piece);
            append_piece_merged(rebuilt, right_piece);
            inserted = TRUE;
        } else {
            append_piece_merged(rebuilt, piece);
        }

        if (!inserted && offset == piece_end) {
            append_piece_merged(rebuilt, inserted_piece);
            inserted = TRUE;
        }

        current_offset = piece_end;
    }

    if (!inserted) {
        append_piece_merged(rebuilt, inserted_piece);
    }

    replace_piece_array(table, rebuilt);
    merge_adjacent_pieces(table);
    table->length += length;
}

void piece_table_delete(PieceTable *table, gsize offset, gsize length) {
    GArray *rebuilt = NULL;
    gsize delete_end = 0;
    gsize current_offset = 0;

    if (length == 0 || offset >= table->length) {
        return;
    }

    delete_end = offset + length;
    if (delete_end > table->length) {
        delete_end = table->length;
    }

    rebuilt = g_array_sized_new(FALSE, FALSE, sizeof(Piece), table->pieces->len);

    for (guint i = 0; i < table->pieces->len; i++) {
        Piece piece = g_array_index(table->pieces, Piece, i);
        gsize piece_start = current_offset;
        gsize piece_end = piece_start + piece.length;

        if (piece_end <= offset || piece_start >= delete_end) {
            append_piece_merged(rebuilt, piece);
        } else {
            if (piece_start < offset) {
                Piece left_piece = piece;
                left_piece.length = offset - piece_start;
                append_piece_merged(rebuilt, left_piece);
            }

            if (piece_end > delete_end) {
                Piece right_piece = piece;
                gsize skipped = delete_end - piece_start;
                right_piece.start += skipped;
                right_piece.length = piece_end - delete_end;
                append_piece_merged(rebuilt, right_piece);
            }
        }

        current_offset = piece_end;
    }

    replace_piece_array(table, rebuilt);
    merge_adjacent_pieces(table);
    table->length -= (delete_end - offset);
}

gchar *piece_table_build_text(const PieceTable *table) {
    GString *rendered = NULL;

    if (table->length == 0) {
        return g_strdup("");
    }

    rendered = g_string_sized_new(table->length);

    for (guint i = 0; i < table->pieces->len; i++) {
        Piece piece = g_array_index(table->pieces, Piece, i);
        const GString *source = piece.source == PIECE_SOURCE_ORIGINAL
            ? table->original_buffer
            : table->add_buffer;

        g_string_append_len(rendered, source->str + piece.start, piece.length);
    }

    return g_string_free(rendered, FALSE);
}

gsize piece_table_length(const PieceTable *table) {
    return table->length;
}
