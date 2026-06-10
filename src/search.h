/**
 * @file search.h
 * @brief Find/replace in the active file, auto-loading lazy chunks as needed.
 */
#ifndef SEARCH_H
#define SEARCH_H

#include "app.h"

/** Find the next match, searching the file on disk when needed. */
void search_find_next(AppWidgets *app);
/** Find the previous match, loading more data only when the search needs it. */
void search_find_prev(AppWidgets *app);
/** Replace the current match and advance to the next one. */
void search_replace_current(AppWidgets *app);
/** Replace every match in the active file. */
void search_replace_all(AppWidgets *app);
#endif
