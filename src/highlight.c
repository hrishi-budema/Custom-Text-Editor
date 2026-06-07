#include "highlight.h"

#include <string.h>

/* ---- Tag colour table ---------------------------------------------------- */

typedef struct {
    const gchar *name;
    const gchar *light_fg;
    const gchar *dark_fg;
} TagDef;

static const TagDef TAG_DEFS[] = {
    { "hl-keyword", "#0000CC", "#569CD6" },
    { "hl-type",    "#007070", "#4EC9B0" },
    { "hl-string",  "#A31515", "#CE9178" },
    { "hl-comment", "#5A8A5A", "#6A9955" },
    { "hl-number",  "#098658", "#B5CEA8" },
    { "hl-preproc", "#800080", "#C586C0" },
    { NULL, NULL, NULL }
};

/* ---- Keyword lists ------------------------------------------------------- */

static const gchar *C_KEYWORDS[] = {
    "auto", "break", "case", "continue", "default", "do", "else",
    "extern", "for", "goto", "if", "inline", "register", "return",
    "sizeof", "static", "struct", "switch", "typedef", "union",
    "volatile", "while", "NULL", "TRUE", "FALSE", "true", "false",
    NULL
};

static const gchar *C_TYPES[] = {
    "char", "const", "double", "enum", "float", "int", "long", "short",
    "signed", "unsigned", "void",
    "int8_t", "int16_t", "int32_t", "int64_t",
    "uint8_t", "uint16_t", "uint32_t", "uint64_t",
    "size_t", "ssize_t", "ptrdiff_t", "intptr_t", "uintptr_t",
    "gboolean", "gchar", "gfloat", "gdouble",
    "gint", "gint8", "gint16", "gint32", "gint64",
    "guint", "guint8", "guint16", "guint32", "guint64",
    "glong", "gulong", "gshort", "gushort",
    "gpointer", "gconstpointer", "gsize", "gssize", "goffset",
    NULL
};

static const gchar *PY_KEYWORDS[] = {
    "and", "as", "assert", "async", "await", "break", "class", "continue",
    "def", "del", "elif", "else", "except", "finally", "for", "from",
    "global", "if", "import", "in", "is", "lambda", "nonlocal", "not",
    "or", "pass", "raise", "return", "try", "while", "with", "yield",
    "True", "False", "None",
    NULL
};

static const gchar *JS_KEYWORDS[] = {
    "async", "await", "break", "case", "catch", "class", "const",
    "continue", "debugger", "default", "delete", "do", "else", "export",
    "extends", "finally", "for", "from", "function", "if", "import",
    "in", "instanceof", "let", "new", "of", "return", "static", "super",
    "switch", "this", "throw", "try", "typeof", "var", "void", "while",
    "with", "yield",
    "true", "false", "null", "undefined", "NaN", "Infinity",
    NULL
};

static const gchar *SH_KEYWORDS[] = {
    "break", "case", "continue", "do", "done", "elif", "else", "esac",
    "fi", "for", "function", "if", "in", "local", "readonly", "return",
    "select", "shift", "source", "then", "time", "until", "while",
    "export", "unset", "read",
    NULL
};

static const gchar *JAVA_KEYWORDS[] = {
    "abstract", "assert", "break", "case", "catch", "class", "const",
    "continue", "default", "do", "else", "enum", "extends", "final",
    "finally", "for", "goto", "if", "implements", "import", "instanceof",
    "interface", "native", "new", "package", "private", "protected",
    "public", "return", "static", "strictfp", "super", "switch",
    "synchronized", "this", "throw", "throws", "transient", "try",
    "volatile", "while", "var", "record", "sealed", "permits", "yield",
    "true", "false", "null",
    NULL
};

static const gchar *JAVA_TYPES[] = {
    "boolean", "byte", "char", "double", "float", "int", "long", "short",
    "void", "String", "Object", "Integer", "Long", "Double", "Float",
    "Boolean", "Byte", "Character", "Short", "Number",
    "List", "ArrayList", "Map", "HashMap", "Set", "HashSet", "LinkedList",
    "Optional", "Stream", "Iterator", "StringBuilder", "Exception",
    NULL
};

/* ---- Utilities ----------------------------------------------------------- */

static gboolean is_in_list(const gchar *word, const gchar **list) {
    for (gint i = 0; list[i] != NULL; i++) {
        if (strcmp(word, list[i]) == 0) return TRUE;
    }
    return FALSE;
}

static void apply_tag_at(AppWidgets *app, const gchar *text,
                          gsize byte_start, gsize byte_end,
                          const gchar *tag_name) {
    if (byte_start >= byte_end) return;

    glong cs = g_utf8_pointer_to_offset(text, text + byte_start);
    glong ce = g_utf8_pointer_to_offset(text, text + byte_end);
    if (cs >= ce) return;

    GtkTextIter s, e;
    gtk_text_buffer_get_iter_at_offset(app->buffer, &s, (gint)cs);
    gtk_text_buffer_get_iter_at_offset(app->buffer, &e, (gint)ce);
    gtk_text_buffer_apply_tag_by_name(app->buffer, tag_name, &s, &e);
}

/* ---- C/C++ tokenizer ----------------------------------------------------- */

static void tokenize_c(AppWidgets *app, const gchar *text, gsize len) {
    gsize i = 0;
    gboolean line_start = TRUE;

    while (i < len) {
        guchar ch = (guchar)text[i];

        /* Block comment */
        if (ch == '/' && i + 1 < len && text[i + 1] == '*') {
            gsize start = i;
            i += 2;
            while (i + 1 < len) {
                if (text[i] == '*' && text[i + 1] == '/') { i += 2; break; }
                i++;
            }
            apply_tag_at(app, text, start, i, "hl-comment");
            line_start = (i > 0 && text[i - 1] == '\n');
            continue;
        }

        /* Line comment */
        if (ch == '/' && i + 1 < len && text[i + 1] == '/') {
            gsize start = i;
            while (i < len && text[i] != '\n') i++;
            apply_tag_at(app, text, start, i, "hl-comment");
            line_start = TRUE;
            continue;
        }

        /* String or char literal */
        if (ch == '"' || ch == '\'') {
            gsize start = i;
            guchar delim = ch;
            i++;
            while (i < len && (guchar)text[i] != delim && text[i] != '\n') {
                if (text[i] == '\\') i++;
                i++;
            }
            if (i < len && (guchar)text[i] == delim) i++;
            apply_tag_at(app, text, start, i, "hl-string");
            line_start = FALSE;
            continue;
        }

        /* Preprocessor directive */
        if (ch == '#' && line_start) {
            gsize start = i;
            while (i < len) {
                if (text[i] == '\\' && i + 1 < len && text[i + 1] == '\n') {
                    i += 2;
                    continue;
                }
                if (text[i] == '\n') break;
                i++;
            }
            apply_tag_at(app, text, start, i, "hl-preproc");
            line_start = TRUE;
            continue;
        }

        /* Number literal */
        if (g_ascii_isdigit(ch) ||
            (ch == '.' && i + 1 < len && g_ascii_isdigit(text[i + 1]))) {
            gsize start = i;
            if (ch == '0' && i + 1 < len &&
                (text[i + 1] == 'x' || text[i + 1] == 'X')) {
                i += 2;
                while (i < len && g_ascii_isxdigit(text[i])) i++;
            } else {
                while (i < len &&
                       (g_ascii_isdigit(text[i]) || text[i] == '.' ||
                        text[i] == 'e' || text[i] == 'E' ||
                        text[i] == 'f' || text[i] == 'F' ||
                        text[i] == 'u' || text[i] == 'U' ||
                        text[i] == 'l' || text[i] == 'L')) i++;
            }
            apply_tag_at(app, text, start, i, "hl-number");
            line_start = FALSE;
            continue;
        }

        /* Identifier / keyword / type */
        if (g_ascii_isalpha(ch) || ch == '_') {
            gsize start = i;
            while (i < len && (g_ascii_isalnum(text[i]) || text[i] == '_')) i++;
            gsize wlen = i - start;
            if (wlen > 0 && wlen < 64) {
                gchar word[64];
                memcpy(word, text + start, wlen);
                word[wlen] = '\0';
                if (is_in_list(word, C_KEYWORDS))
                    apply_tag_at(app, text, start, i, "hl-keyword");
                else if (is_in_list(word, C_TYPES))
                    apply_tag_at(app, text, start, i, "hl-type");
            }
            line_start = FALSE;
            continue;
        }

        if (ch == '\n')           line_start = TRUE;
        else if (!g_ascii_isspace(ch)) line_start = FALSE;
        i++;
    }
}

/* ---- Python tokenizer ---------------------------------------------------- */

static void tokenize_python(AppWidgets *app, const gchar *text, gsize len) {
    gsize i = 0;

    while (i < len) {
        guchar ch = (guchar)text[i];

        /* Comment */
        if (ch == '#') {
            gsize start = i;
            while (i < len && text[i] != '\n') i++;
            apply_tag_at(app, text, start, i, "hl-comment");
            continue;
        }

        /* Strings — try triple-quote first */
        if (ch == '"' || ch == '\'') {
            gsize start = i;
            guchar q    = ch;
            gboolean triple =
                (i + 2 < len && text[i + 1] == q && text[i + 2] == q);

            if (triple) {
                i += 3;
                while (i + 2 < len) {
                    if ((guchar)text[i]     == q &&
                        (guchar)text[i + 1] == q &&
                        (guchar)text[i + 2] == q) {
                        i += 3;
                        break;
                    }
                    if (text[i] == '\\') i++;
                    i++;
                }
            } else {
                i++;
                while (i < len && (guchar)text[i] != q && text[i] != '\n') {
                    if (text[i] == '\\') i++;
                    i++;
                }
                if (i < len && (guchar)text[i] == q) i++;
            }
            apply_tag_at(app, text, start, i, "hl-string");
            continue;
        }

        /* Decorator */
        if (ch == '@') {
            gsize start = i++;
            while (i < len && (g_ascii_isalnum(text[i]) || text[i] == '_' ||
                               text[i] == '.')) i++;
            apply_tag_at(app, text, start, i, "hl-preproc");
            continue;
        }

        /* Number */
        if (g_ascii_isdigit(ch) ||
            (ch == '.' && i + 1 < len && g_ascii_isdigit(text[i + 1]))) {
            gsize start = i;
            while (i < len &&
                   (g_ascii_isalnum(text[i]) || text[i] == '.' ||
                    text[i] == '_')) i++;
            apply_tag_at(app, text, start, i, "hl-number");
            continue;
        }

        /* Identifier / keyword */
        if (g_ascii_isalpha(ch) || ch == '_') {
            gsize start = i;
            while (i < len && (g_ascii_isalnum(text[i]) || text[i] == '_')) i++;
            gsize wlen = i - start;
            if (wlen > 0 && wlen < 64) {
                gchar word[64];
                memcpy(word, text + start, wlen);
                word[wlen] = '\0';
                if (is_in_list(word, PY_KEYWORDS))
                    apply_tag_at(app, text, start, i, "hl-keyword");
            }
            continue;
        }

        i++;
    }
}

/* ---- JavaScript/TypeScript tokenizer ------------------------------------- */

static void tokenize_js(AppWidgets *app, const gchar *text, gsize len) {
    gsize i = 0;

    while (i < len) {
        guchar ch = (guchar)text[i];

        /* Block comment */
        if (ch == '/' && i + 1 < len && text[i + 1] == '*') {
            gsize start = i;
            i += 2;
            while (i + 1 < len) {
                if (text[i] == '*' && text[i + 1] == '/') { i += 2; break; }
                i++;
            }
            apply_tag_at(app, text, start, i, "hl-comment");
            continue;
        }

        /* Line comment */
        if (ch == '/' && i + 1 < len && text[i + 1] == '/') {
            gsize start = i;
            while (i < len && text[i] != '\n') i++;
            apply_tag_at(app, text, start, i, "hl-comment");
            continue;
        }

        /* String / template literal */
        if (ch == '"' || ch == '\'' || ch == '`') {
            gsize start  = i;
            guchar delim = ch;
            i++;
            while (i < len && (guchar)text[i] != delim) {
                if (text[i] == '\\') i++;
                if (text[i] == '\n' && delim != '`') break;
                i++;
            }
            if (i < len && (guchar)text[i] == delim) i++;
            apply_tag_at(app, text, start, i, "hl-string");
            continue;
        }

        /* Number */
        if (g_ascii_isdigit(ch) ||
            (ch == '.' && i + 1 < len && g_ascii_isdigit(text[i + 1]))) {
            gsize start = i;
            if (ch == '0' && i + 1 < len &&
                (text[i + 1] == 'x' || text[i + 1] == 'X' ||
                 text[i + 1] == 'b' || text[i + 1] == 'B' ||
                 text[i + 1] == 'o' || text[i + 1] == 'O')) {
                i += 2;
                while (i < len && g_ascii_isalnum(text[i])) i++;
            } else {
                while (i < len &&
                       (g_ascii_isdigit(text[i]) || text[i] == '.' ||
                        text[i] == 'e' || text[i] == 'E' ||
                        text[i] == 'n' || text[i] == '_')) i++;
            }
            apply_tag_at(app, text, start, i, "hl-number");
            continue;
        }

        /* Identifier / keyword */
        if (g_ascii_isalpha(ch) || ch == '_' || ch == '$') {
            gsize start = i;
            while (i < len && (g_ascii_isalnum(text[i]) || text[i] == '_' ||
                               text[i] == '$')) i++;
            gsize wlen = i - start;
            if (wlen > 0 && wlen < 64) {
                gchar word[64];
                memcpy(word, text + start, wlen);
                word[wlen] = '\0';
                if (is_in_list(word, JS_KEYWORDS))
                    apply_tag_at(app, text, start, i, "hl-keyword");
            }
            continue;
        }

        i++;
    }
}

/* ---- Java tokenizer ------------------------------------------------------ */

static void tokenize_java(AppWidgets *app, const gchar *text, gsize len) {
    gsize i = 0;

    while (i < len) {
        guchar ch = (guchar)text[i];

        /* Block comment */
        if (ch == '/' && i + 1 < len && text[i + 1] == '*') {
            gsize start = i;
            i += 2;
            while (i + 1 < len) {
                if (text[i] == '*' && text[i + 1] == '/') { i += 2; break; }
                i++;
            }
            apply_tag_at(app, text, start, i, "hl-comment");
            continue;
        }

        /* Line comment */
        if (ch == '/' && i + 1 < len && text[i + 1] == '/') {
            gsize start = i;
            while (i < len && text[i] != '\n') i++;
            apply_tag_at(app, text, start, i, "hl-comment");
            continue;
        }

        /* String literal */
        if (ch == '"') {
            gsize start = i++;
            /* Text block: """ ... """ (Java 13+) */
            if (i + 1 < len && text[i] == '"' && text[i + 1] == '"') {
                i += 2;
                while (i + 2 < len) {
                    if (text[i] == '"' && text[i+1] == '"' && text[i+2] == '"') {
                        i += 3; break;
                    }
                    i++;
                }
            } else {
                while (i < len && text[i] != '"' && text[i] != '\n') {
                    if (text[i] == '\\') i++;
                    i++;
                }
                if (i < len && text[i] == '"') i++;
            }
            apply_tag_at(app, text, start, i, "hl-string");
            continue;
        }

        /* Char literal */
        if (ch == '\'') {
            gsize start = i++;
            while (i < len && text[i] != '\'' && text[i] != '\n') {
                if (text[i] == '\\') i++;
                i++;
            }
            if (i < len && text[i] == '\'') i++;
            apply_tag_at(app, text, start, i, "hl-string");
            continue;
        }

        /* Annotation */
        if (ch == '@') {
            gsize start = i++;
            while (i < len && (g_ascii_isalnum(text[i]) || text[i] == '_')) i++;
            apply_tag_at(app, text, start, i, "hl-preproc");
            continue;
        }

        /* Number */
        if (g_ascii_isdigit(ch) ||
            (ch == '.' && i + 1 < len && g_ascii_isdigit(text[i + 1]))) {
            gsize start = i;
            if (ch == '0' && i + 1 < len &&
                (text[i+1] == 'x' || text[i+1] == 'X' ||
                 text[i+1] == 'b' || text[i+1] == 'B')) {
                i += 2;
                while (i < len && g_ascii_isalnum(text[i])) i++;
            } else {
                while (i < len &&
                       (g_ascii_isdigit(text[i]) || text[i] == '.' ||
                        text[i] == 'e' || text[i] == 'E' ||
                        text[i] == 'f' || text[i] == 'F' ||
                        text[i] == 'l' || text[i] == 'L' ||
                        text[i] == '_')) i++;
            }
            apply_tag_at(app, text, start, i, "hl-number");
            continue;
        }

        /* Identifier / keyword / type */
        if (g_ascii_isalpha(ch) || ch == '_') {
            gsize start = i;
            while (i < len && (g_ascii_isalnum(text[i]) || text[i] == '_')) i++;
            gsize wlen = i - start;
            if (wlen > 0 && wlen < 64) {
                gchar word[64];
                memcpy(word, text + start, wlen);
                word[wlen] = '\0';
                if (is_in_list(word, JAVA_KEYWORDS))
                    apply_tag_at(app, text, start, i, "hl-keyword");
                else if (is_in_list(word, JAVA_TYPES))
                    apply_tag_at(app, text, start, i, "hl-type");
            }
            continue;
        }

        i++;
    }
}

/* ---- CSS tokenizer ------------------------------------------------------- */

static void tokenize_css(AppWidgets *app, const gchar *text, gsize len) {
    gsize i = 0;
    gint  depth = 0;   /* brace depth: 0 = selector region, 1+ = rule body */

    while (i < len) {
        guchar ch = (guchar)text[i];

        /* Block comment */
        if (ch == '/' && i + 1 < len && text[i + 1] == '*') {
            gsize start = i;
            i += 2;
            while (i + 1 < len) {
                if (text[i] == '*' && text[i + 1] == '/') { i += 2; break; }
                i++;
            }
            apply_tag_at(app, text, start, i, "hl-comment");
            continue;
        }

        /* String */
        if (ch == '"' || ch == '\'') {
            gsize start = i;
            guchar q = ch; i++;
            while (i < len && (guchar)text[i] != q && text[i] != '\n') {
                if (text[i] == '\\') i++;
                i++;
            }
            if (i < len) i++;
            apply_tag_at(app, text, start, i, "hl-string");
            continue;
        }

        /* At-rule: @media, @import, @keyframes … */
        if (ch == '@') {
            gsize start = i++;
            while (i < len && (g_ascii_isalnum(text[i]) || text[i] == '-')) i++;
            apply_tag_at(app, text, start, i, "hl-preproc");
            continue;
        }

        /* Hex colour or ID selector: # followed by hex digits */
        if (ch == '#' && i + 1 < len && g_ascii_isxdigit(text[i + 1])) {
            gsize start = i++;
            while (i < len && g_ascii_isxdigit(text[i])) i++;
            apply_tag_at(app, text, start, i, "hl-number");
            continue;
        }

        /* Brace tracking */
        if (ch == '{') { depth++; i++; continue; }
        if (ch == '}') { if (depth > 0) depth--; i++; continue; }

        /* Property name inside a rule body: word immediately before ':' */
        if (depth > 0 && (g_ascii_isalpha(ch) || ch == '-')) {
            gsize start = i;
            while (i < len && (g_ascii_isalnum(text[i]) || text[i] == '-')) i++;
            /* peek for ':' (allow optional spaces) */
            gsize j = i;
            while (j < len && text[j] == ' ') j++;
            if (j < len && text[j] == ':' && (j + 1 >= len || text[j + 1] != ':')) {
                apply_tag_at(app, text, start, i, "hl-type");
            }
            continue;
        }

        /* Number with optional unit (px, em, rem, %, …) */
        if (g_ascii_isdigit(ch) ||
            (ch == '.' && i + 1 < len && g_ascii_isdigit(text[i + 1]))) {
            gsize start = i;
            while (i < len && (g_ascii_isdigit(text[i]) || text[i] == '.')) i++;
            /* unit suffix */
            while (i < len && g_ascii_isalpha(text[i])) i++;
            /* % */
            if (i < len && text[i] == '%') i++;
            apply_tag_at(app, text, start, i, "hl-number");
            continue;
        }

        i++;
    }
}

/* ---- HTML tokenizer ------------------------------------------------------ */

static void tokenize_html(AppWidgets *app, const gchar *text, gsize len) {
    gsize i = 0;

    while (i < len) {
        if ((guchar)text[i] != '<') { i++; continue; }

        /* HTML comment: <!-- ... --> */
        if (i + 3 < len &&
            text[i+1] == '!' && text[i+2] == '-' && text[i+3] == '-') {
            gsize start = i;
            i += 4;
            while (i + 2 < len) {
                if (text[i] == '-' && text[i+1] == '-' && text[i+2] == '>') {
                    i += 3; break;
                }
                i++;
            }
            apply_tag_at(app, text, start, i, "hl-comment");
            continue;
        }

        /* DOCTYPE / CDATA: <! ... > */
        if (i + 1 < len && text[i+1] == '!') {
            gsize start = i;
            while (i < len && text[i] != '>') i++;
            if (i < len) i++;
            apply_tag_at(app, text, start, i, "hl-preproc");
            continue;
        }

        /* Tag: < [/] tagname attributes > */
        i++;  /* skip '<' */
        if (i < len && text[i] == '/') i++;  /* skip '/' for closing tags */

        /* Tag name */
        gsize name_start = i;
        while (i < len && (g_ascii_isalnum(text[i]) ||
                            text[i] == '-' || text[i] == ':')) i++;
        if (i > name_start)
            apply_tag_at(app, text, name_start, i, "hl-keyword");

        /* Attributes until '>' or '/>' */
        while (i < len && text[i] != '>') {
            guchar ach = (guchar)text[i];

            /* Attribute name */
            if (g_ascii_isalpha(ach) || ach == '_' || ach == '-') {
                gsize astart = i;
                while (i < len && (g_ascii_isalnum(text[i]) ||
                                    text[i] == '-' || text[i] == '_' ||
                                    text[i] == ':')) i++;
                apply_tag_at(app, text, astart, i, "hl-type");
                continue;
            }

            /* Attribute value */
            if (ach == '"' || ach == '\'') {
                gsize vstart = i;
                guchar q = ach; i++;
                while (i < len && (guchar)text[i] != q) i++;
                if (i < len) i++;
                apply_tag_at(app, text, vstart, i, "hl-string");
                continue;
            }

            i++;
        }
        if (i < len) i++;  /* skip '>' */
    }
}

/* ---- Shell tokenizer ----------------------------------------------------- */

static void tokenize_shell(AppWidgets *app, const gchar *text, gsize len) {
    gsize i = 0;

    while (i < len) {
        guchar ch = (guchar)text[i];

        /* Comment */
        if (ch == '#') {
            gsize start = i;
            while (i < len && text[i] != '\n') i++;
            apply_tag_at(app, text, start, i, "hl-comment");
            continue;
        }

        /* Single-quoted string (no escapes) */
        if (ch == '\'') {
            gsize start = i++;
            while (i < len && text[i] != '\'') i++;
            if (i < len) i++;
            apply_tag_at(app, text, start, i, "hl-string");
            continue;
        }

        /* Double-quoted string */
        if (ch == '"') {
            gsize start = i++;
            while (i < len && text[i] != '"') {
                if (text[i] == '\\') i++;
                i++;
            }
            if (i < len) i++;
            apply_tag_at(app, text, start, i, "hl-string");
            continue;
        }

        /* Number */
        if (g_ascii_isdigit(ch)) {
            gsize start = i;
            while (i < len && g_ascii_isdigit(text[i])) i++;
            apply_tag_at(app, text, start, i, "hl-number");
            continue;
        }

        /* Identifier / keyword */
        if (g_ascii_isalpha(ch) || ch == '_') {
            gsize start = i;
            while (i < len && (g_ascii_isalnum(text[i]) || text[i] == '_')) i++;
            gsize wlen = i - start;
            if (wlen > 0 && wlen < 64) {
                gchar word[64];
                memcpy(word, text + start, wlen);
                word[wlen] = '\0';
                if (is_in_list(word, SH_KEYWORDS))
                    apply_tag_at(app, text, start, i, "hl-keyword");
            }
            continue;
        }

        i++;
    }
}

/* ---- Tag initialisation -------------------------------------------------- */

void highlight_init(AppWidgets *app) {
    app->syntax_highlight = TRUE;
    app->highlight_lang   = HL_NONE;
    app->highlight_idle_id = 0;

    for (gint i = 0; TAG_DEFS[i].name != NULL; i++) {
        gtk_text_buffer_create_tag(app->buffer, TAG_DEFS[i].name,
                                    "foreground", TAG_DEFS[i].light_fg,
                                    NULL);
    }
}

void highlight_free(AppWidgets *app) {
    highlight_cancel(app);
}

/* ---- Color update (call after dark/light mode change) -------------------- */

void highlight_update_colors(AppWidgets *app) {
    GtkTextTagTable *table = gtk_text_buffer_get_tag_table(app->buffer);

    for (gint i = 0; TAG_DEFS[i].name != NULL; i++) {
        GtkTextTag *tag = gtk_text_tag_table_lookup(table, TAG_DEFS[i].name);
        if (tag == NULL) continue;
        g_object_set(tag, "foreground",
                     app->dark_mode ? TAG_DEFS[i].dark_fg
                                    : TAG_DEFS[i].light_fg,
                     NULL);
    }

    /* Re-apply so existing highlighted text picks up the new colours */
    if (app->syntax_highlight) highlight_apply(app);
}

/* ---- Language detection -------------------------------------------------- */

void highlight_detect_language(AppWidgets *app) {
    app->highlight_lang = HL_NONE;
    if (app->current_file == NULL) return;

    gchar *name = g_path_get_basename(app->current_file);
    if (name == NULL) return;

    const gchar *dot = strrchr(name, '.');
    if (dot != NULL) {
        dot++; /* skip the '.' */

        if (g_ascii_strcasecmp(dot, "c")   == 0 ||
            g_ascii_strcasecmp(dot, "h")   == 0 ||
            g_ascii_strcasecmp(dot, "cpp") == 0 ||
            g_ascii_strcasecmp(dot, "cc")  == 0 ||
            g_ascii_strcasecmp(dot, "cxx") == 0 ||
            g_ascii_strcasecmp(dot, "hpp") == 0)
            app->highlight_lang = HL_C;

        else if (g_ascii_strcasecmp(dot, "py")  == 0 ||
                 g_ascii_strcasecmp(dot, "pyw") == 0)
            app->highlight_lang = HL_PYTHON;

        else if (g_ascii_strcasecmp(dot, "js")  == 0 ||
                 g_ascii_strcasecmp(dot, "ts")  == 0 ||
                 g_ascii_strcasecmp(dot, "jsx") == 0 ||
                 g_ascii_strcasecmp(dot, "tsx") == 0 ||
                 g_ascii_strcasecmp(dot, "mjs") == 0)
            app->highlight_lang = HL_JAVASCRIPT;

        else if (g_ascii_strcasecmp(dot, "sh")   == 0 ||
                 g_ascii_strcasecmp(dot, "bash") == 0 ||
                 g_ascii_strcasecmp(dot, "zsh")  == 0)
            app->highlight_lang = HL_SHELL;

        else if (g_ascii_strcasecmp(dot, "java") == 0)
            app->highlight_lang = HL_JAVA;

        else if (g_ascii_strcasecmp(dot, "css")  == 0)
            app->highlight_lang = HL_CSS;

        else if (g_ascii_strcasecmp(dot, "html") == 0 ||
                 g_ascii_strcasecmp(dot, "htm")  == 0 ||
                 g_ascii_strcasecmp(dot, "xml")  == 0 ||
                 g_ascii_strcasecmp(dot, "svg")  == 0)
            app->highlight_lang = HL_HTML;
    }

    g_free(name);
}

/* ---- Core apply / clear -------------------------------------------------- */

void highlight_clear(AppWidgets *app) {
    GtkTextIter s, e;
    gtk_text_buffer_get_bounds(app->buffer, &s, &e);

    for (gint i = 0; TAG_DEFS[i].name != NULL; i++) {
        gtk_text_buffer_remove_tag_by_name(app->buffer, TAG_DEFS[i].name,
                                            &s, &e);
    }
}

void highlight_apply(AppWidgets *app) {
    if (!app->syntax_highlight) return;
    if (app->highlight_lang == HL_NONE) {
        highlight_clear(app);
        return;
    }

    /* Get full buffer text */
    GtkTextIter bstart, bend;
    gtk_text_buffer_get_bounds(app->buffer, &bstart, &bend);
    gchar *text = gtk_text_buffer_get_text(app->buffer, &bstart, &bend, FALSE);
    gsize  len  = strlen(text);

    /* Clear existing highlight tags */
    highlight_clear(app);

    /* Dispatch to language tokenizer */
    switch ((HighlightLanguage)app->highlight_lang) {
    case HL_C:          tokenize_c(app, text, len);      break;
    case HL_PYTHON:     tokenize_python(app, text, len); break;
    case HL_JAVASCRIPT: tokenize_js(app, text, len);     break;
    case HL_SHELL:      tokenize_shell(app, text, len);  break;
    case HL_JAVA:       tokenize_java(app, text, len);   break;
    case HL_CSS:        tokenize_css(app, text, len);    break;
    case HL_HTML:       tokenize_html(app, text, len);   break;
    default:            break;
    }

    g_free(text);
}

/* ---- Debounced scheduling ------------------------------------------------ */

static gboolean highlight_idle_cb(gpointer user_data) {
    AppWidgets *app = user_data;
    app->highlight_idle_id = 0;
    highlight_apply(app);
    return G_SOURCE_REMOVE;
}

void highlight_schedule(AppWidgets *app) {
    if (!app->syntax_highlight || app->highlight_lang == HL_NONE) return;
    if (app->highlight_idle_id != 0) {
        g_source_remove(app->highlight_idle_id);
    }
    app->highlight_idle_id = g_timeout_add(150, highlight_idle_cb, app);
}

void highlight_cancel(AppWidgets *app) {
    if (app->highlight_idle_id != 0) {
        g_source_remove(app->highlight_idle_id);
        app->highlight_idle_id = 0;
    }
}

/* ---- Feature toggle ------------------------------------------------------ */

void toggle_syntax_highlight(AppWidgets *app, gboolean active) {
    app->syntax_highlight = active;
    if (active) {
        highlight_apply(app);
    } else {
        highlight_cancel(app);
        highlight_clear(app);
    }
    set_status(app, active ? "Syntax highlighting on." : "Syntax highlighting off.");
}
