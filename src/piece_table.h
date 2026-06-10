/**
 * @file piece_table.h
 * @brief Piece-table editing model used by the text editor.
 */
#ifndef PIECE_TABLE_H
#define PIECE_TABLE_H

#include <glib.h>

/** Selects whether a piece points into the original file buffer or the add buffer. */
typedef enum {
    PIECE_SOURCE_ORIGINAL,
    PIECE_SOURCE_ADD
} PieceSource;

/** A single visible slice of text inside the piece table. */
typedef struct {
    PieceSource source;
    gsize start;
    gsize length;
} Piece;

/** Opaque handle for the piece-table data structure. */
typedef struct _PieceTable PieceTable;

/** Create an empty piece table. */
PieceTable *piece_table_new(void);
/** Free a piece table and all memory it owns. */
void piece_table_free(PieceTable *table);
/** Remove all content from the piece table. */
void piece_table_clear(PieceTable *table);
/** Seed the table with text that belongs to the original file buffer. */
void piece_table_append_original(PieceTable *table, const gchar *text, gsize length);
/** Insert new text at a byte offset in the visible document. */
void piece_table_insert(PieceTable *table, gsize offset, const gchar *text, gsize length);
/** Delete a byte range from the visible document. */
void piece_table_delete(PieceTable *table, gsize offset, gsize length);
/** Build and return the full visible document as a new string. */
gchar *piece_table_build_text(const PieceTable *table);
/** Return the visible document length in bytes. */
gsize piece_table_length(const PieceTable *table);

#endif
