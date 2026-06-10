/**
 * @file highlight.h
 * @brief Syntax-highlighting setup, scheduling, and language detection.
 */
#ifndef HIGHLIGHT_H
#define HIGHLIGHT_H

#include "app.h"

/** Supported syntax-highlighting language modes. */
typedef enum {
    HL_NONE       = 0,
    HL_C          = 1,
    HL_PYTHON     = 2,
    HL_JAVASCRIPT = 3,
    HL_SHELL      = 4,
    HL_JAVA       = 5,
    HL_CSS        = 6,
    HL_HTML       = 7
} HighlightLanguage;

/** Create syntax-highlighting tags for the current buffer. */
void highlight_init(AppWidgets *app);
/** Free any pending highlight work owned by the app. */
void highlight_free(AppWidgets *app);
/** Pick a highlight mode from the current file name. */
void highlight_detect_language(AppWidgets *app);
/** Re-tokenize the current buffer and apply syntax tags immediately. */
void highlight_apply(AppWidgets *app);
/** Schedule a deferred syntax-highlighting pass. */
void highlight_schedule(AppWidgets *app);
/** Cancel any scheduled highlight pass that has not run yet. */
void highlight_cancel(AppWidgets *app);
/** Remove syntax tags from the current buffer. */
void highlight_clear(AppWidgets *app);
/** Update syntax tag colors after a theme change. */
void highlight_update_colors(AppWidgets *app);
/** Turn syntax highlighting on or off for the active buffer. */
void toggle_syntax_highlight(AppWidgets *app, gboolean active);

#endif
