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

void highlight_init(AppWidgets *app);
void highlight_free(AppWidgets *app);
void highlight_detect_language(AppWidgets *app);
void highlight_apply(AppWidgets *app);
void highlight_schedule(AppWidgets *app);
void highlight_cancel(AppWidgets *app);
void highlight_clear(AppWidgets *app);
void highlight_update_colors(AppWidgets *app);
void toggle_syntax_highlight(AppWidgets *app, gboolean active);

#endif
