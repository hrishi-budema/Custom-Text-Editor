#include "autocorrect.h"
#include "history.h"

#include <string.h>

typedef struct {
    AppWidgets *app;
    gint start_char_offset;
    gint end_char_offset;
    gchar *replacement;
} PendingCorrection;

typedef struct {
    const gchar *typo;
    const gchar *correction;
} AutocorrectEntry;

static const AutocorrectEntry corrections[] = {
    { "teh",         "the"          },
    { "hte",         "the"          },
    { "adn",         "and"          },
    { "nad",         "and"          },
    { "thsi",        "this"         },
    { "taht",        "that"         },
    { "wiht",        "with"         },
    { "wihch",       "which"        },
    { "wich",        "which"        },
    { "wnat",        "want"         },
    { "waht",        "what"         },
    { "jsut",        "just"         },
    { "mkae",        "make"         },
    { "mroe",        "more"         },
    { "form",        "from"         },
    { "fomr",        "from"         },
    { "hav",         "have"         },
    { "ahve",        "have"         },
    { "thier",       "their"        },
    { "freind",      "friend"       },
    { "untill",      "until"        },
    { "becuase",     "because"      },
    { "recieve",     "receive"      },
    { "beleive",     "believe"      },
    { "occured",     "occurred"     },
    { "occurance",   "occurrence"   },
    { "occassion",   "occasion"     },
    { "seperate",    "separate"     },
    { "definately",  "definitely"   },
    { "definatly",   "definitely"   },
    { "neccessary",  "necessary"    },
    { "accomodate",  "accommodate"  },
    { "adress",      "address"      },
    { "collegue",    "colleague"    },
    { "enviroment",  "environment"  },
    { "existance",   "existence"    },
    { "maintainance","maintenance"  },
    { "millenium",   "millennium"   },
    { "noticable",   "noticeable"   },
    { "persue",      "pursue"       },
    { "priviledge",  "privilege"    },
    { "rythm",       "rhythm"       },
    { "sucess",      "success"      },
    { "tommorow",    "tomorrow"     },
    { "tommorrow",   "tomorrow"     },
    { "truely",      "truly"        },
    { "wierd",       "weird"        },
    { "begining",    "beginning"    },
    { "calender",    "calendar"     },
    { "liason",      "liaison"      },
    { NULL,          NULL           }
};

const gchar *autocorrect_lookup(const gchar *word) {
    for (gint i = 0; corrections[i].typo != NULL; i++) {
        if (g_ascii_strcasecmp(word, corrections[i].typo) == 0) {
            return corrections[i].correction;
        }
    }
    return NULL;
}

static gboolean apply_correction(gpointer user_data) {
    PendingCorrection *pc = user_data;
    AppWidgets *app = pc->app;
    GtkTextIter start;
    GtkTextIter end;

    app->autocorrect_pending = NULL;
    app->autocorrect_idle_id = 0;

    gtk_text_buffer_get_iter_at_offset(app->buffer, &start, pc->start_char_offset);
    gtk_text_buffer_get_iter_at_offset(app->buffer, &end, pc->end_char_offset);

    app->ignore_buffer_changes = TRUE;
    gtk_text_buffer_delete(app->buffer, &start, &end);
    gtk_text_buffer_insert(app->buffer, &start, pc->replacement, -1);
    app->ignore_buffer_changes = FALSE;

    sync_piece_table_with_buffer(app);
    set_modified(app, TRUE);

    g_free(pc->replacement);
    g_free(pc);
    return G_SOURCE_REMOVE;
}

void autocorrect_cancel_pending(AppWidgets *app) {
    if (app->autocorrect_idle_id != 0) {
        g_source_remove(app->autocorrect_idle_id);
        app->autocorrect_idle_id = 0;
    }

    if (app->autocorrect_pending != NULL) {
        PendingCorrection *pc = app->autocorrect_pending;
        g_free(pc->replacement);
        g_free(pc);
        app->autocorrect_pending = NULL;
    }
}

void autocorrect_on_insert(GtkTextBuffer *buffer, GtkTextIter *location,
                            gchar *text, gint len, gpointer user_data) {
    AppWidgets *app = user_data;
    GtkTextIter word_end;
    GtkTextIter word_start;
    gchar *word = NULL;
    gchar *lower_word = NULL;
    const gchar *correction = NULL;
    gchar *replacement = NULL;
    PendingCorrection *pc = NULL;
    gboolean is_separator = FALSE;

    if (app->ignore_buffer_changes || !app->autocorrect_enabled) {
        return;
    }

    for (gint i = 0; i < len; i++) {
        guchar ch = (guchar)text[i];

        if (ch == ' ' || ch == '\n' || ch == '\t' ||
            ch == '.' || ch == ',' || ch == '!' ||
            ch == '?' || ch == ';' || ch == ':') {
            is_separator = TRUE;
            break;
        }
    }

    if (!is_separator) {
        return;
    }

    word_end = *location;
    gtk_text_iter_backward_chars(&word_end, (gint)g_utf8_strlen(text, len));

    word_start = word_end;

    while (!gtk_text_iter_is_start(&word_start)) {
        GtkTextIter prev = word_start;

        if (!gtk_text_iter_backward_char(&prev)) {
            break;
        }

        gunichar ch = gtk_text_iter_get_char(&prev);

        if (!g_unichar_isalpha(ch)) {
            break;
        }

        word_start = prev;
    }

    if (gtk_text_iter_equal(&word_start, &word_end)) {
        return;
    }

    word = gtk_text_buffer_get_text(buffer, &word_start, &word_end, FALSE);
    lower_word = g_utf8_strdown(word, -1);
    correction = autocorrect_lookup(lower_word);
    g_free(lower_word);

    if (correction == NULL) {
        g_free(word);
        return;
    }

    if (g_unichar_isupper(g_utf8_get_char(word))) {
        glong first_len = g_utf8_next_char(correction) - correction;
        gchar *first_up = g_utf8_strup(correction, first_len);
        replacement = g_strconcat(first_up, correction + first_len, NULL);
        g_free(first_up);
    } else {
        replacement = g_strdup(correction);
    }

    g_free(word);

    autocorrect_cancel_pending(app);

    pc = g_new0(PendingCorrection, 1);
    pc->app = app;
    pc->start_char_offset = gtk_text_iter_get_offset(&word_start);
    pc->end_char_offset = gtk_text_iter_get_offset(&word_end);
    pc->replacement = replacement;

    app->autocorrect_pending = pc;
    app->autocorrect_idle_id = g_idle_add(apply_correction, pc);
}
