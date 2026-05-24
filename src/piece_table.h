#ifndef PIECE_TABLE_H
#define PIECE_TABLE_H

#include <glib.h>

typedef enum {
    PIECE_SOURCE_ORIGINAL,
    PIECE_SOURCE_ADD
} PieceSource;

typedef struct {
    PieceSource source;
    gsize start;
    gsize length;
} Piece;

typedef struct _PieceTable PieceTable;

PieceTable *piece_table_new(void);
void piece_table_free(PieceTable *table);
void piece_table_clear(PieceTable *table);
void piece_table_append_original(PieceTable *table, const gchar *text, gsize length);
void piece_table_insert(PieceTable *table, gsize offset, const gchar *text, gsize length);
void piece_table_delete(PieceTable *table, gsize offset, gsize length);
gchar *piece_table_build_text(const PieceTable *table);
gsize piece_table_length(const PieceTable *table);

#endif
