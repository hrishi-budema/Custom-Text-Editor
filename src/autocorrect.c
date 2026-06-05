#include "autocorrect.h"
#include "features.h"
#include "highlight.h"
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
    /* ---- transposition / finger-swap typos ---- */
    { "teh",           "the"            },
    { "hte",           "the"            },
    { "adn",           "and"            },
    { "nad",           "and"            },
    { "nda",           "and"            },
    { "thsi",          "this"           },
    { "tihs",          "this"           },
    { "taht",          "that"           },
    { "wiht",          "with"           },
    { "whit",          "with"           },
    { "wihch",         "which"          },
    { "wich",          "which"          },
    { "whcih",         "which"          },
    { "wnat",          "want"           },
    { "waht",          "what"           },
    { "jsut",          "just"           },
    { "mkae",          "make"           },
    { "maek",          "make"           },
    { "mroe",          "more"           },
    { "moer",          "more"           },
    { "fomr",          "from"           },
    { "hav",           "have"           },
    { "ahve",          "have"           },
    { "hvae",          "have"           },
    { "fo",            "of"             },
    { "ot",            "to"             },
    { "hwo",           "how"            },
    { "nto",           "not"            },
    { "yuo",           "you"            },
    { "oyu",           "you"            },
    { "yuor",          "your"          },
    { "yoru",          "your"           },
    { "tehy",          "they"           },
    { "htey",          "they"           },
    { "ont",           "not"            },
    { "thna",          "than"           },
    { "tahn",          "than"           },
    { "becoe",         "become"         },
    { "beocme",        "become"         },
    { "knwo",          "know"           },
    { "konw",          "know"           },
    { "jsut",          "just"           },
    { "kno",           "know"           },
    { "stil",          "still"          },
    { "stll",          "still"          },
    { "wull",          "will"           },
    { "woud",          "would"          },
    { "wolud",         "would"          },
    { "cuold",         "could"          },
    { "coudl",         "could"          },
    { "shoudl",        "should"         },
    { "shuold",        "should"         },
    { "cna",           "can"            },
    { "nad",           "and"            },
    { "tihs",          "this"           },
    { "abotu",         "about"          },
    { "aobut",         "about"          },
    { "peopel",        "people"         },
    { "peolpe",        "people"         },
    { "tiem",          "time"           },
    { "liek",          "like"           },
    { "lke",           "like"           },
    { "ot",            "to"             },
    { "gt",            "get"            },
    { "wya",           "way"            },
    { "amke",          "make"           },
    { "giv",           "give"           },
    { "giev",          "give"           },
    { "tak",           "take"           },
    { "taek",          "take"           },
    { "ues",           "use"            },
    { "sue",           "use"            },
    { "loo",           "look"           },
    { "loik",          "look"           },
    { "fist",          "first"          },
    { "frst",          "first"          },
    { "yeras",         "years"          },
    { "yaers",         "years"          },

    /* ---- classic spelling mistakes ---- */
    { "thier",         "their"          },
    { "freind",        "friend"         },
    { "frined",        "friend"         },
    { "untill",        "until"          },
    { "becuase",       "because"        },
    { "becasue",       "because"        },
    { "recieve",       "receive"        },
    { "recive",        "receive"        },
    { "beleive",       "believe"        },
    { "bleieve",       "believe"        },
    { "occured",       "occurred"       },
    { "occured",       "occurred"       },
    { "occurance",     "occurrence"     },
    { "occassion",     "occasion"       },
    { "occasoin",      "occasion"       },
    { "seperate",      "separate"       },
    { "seprate",       "separate"       },
    { "definately",    "definitely"     },
    { "definatly",     "definitely"     },
    { "definitly",     "definitely"     },
    { "defintely",     "definitely"     },
    { "neccessary",    "necessary"      },
    { "necessery",     "necessary"      },
    { "neccesary",     "necessary"      },
    { "accomodate",    "accommodate"    },
    { "acommodate",    "accommodate"    },
    { "adress",        "address"        },
    { "adres",         "address"        },
    { "collegue",      "colleague"      },
    { "colleage",      "colleague"      },
    { "enviroment",    "environment"    },
    { "enviornment",   "environment"    },
    { "existance",     "existence"      },
    { "existense",     "existence"      },
    { "maintainance",  "maintenance"    },
    { "maintanance",   "maintenance"    },
    { "maintenence",   "maintenance"    },
    { "millenium",     "millennium"     },
    { "noticable",     "noticeable"     },
    { "persue",        "pursue"         },
    { "peruse",        "pursue"         },
    { "priviledge",    "privilege"      },
    { "privelege",     "privilege"      },
    { "rythm",         "rhythm"         },
    { "rythmn",        "rhythm"         },
    { "sucess",        "success"        },
    { "succes",        "success"        },
    { "succeess",      "success"        },
    { "tommorow",      "tomorrow"       },
    { "tommorrow",     "tomorrow"       },
    { "tomorow",       "tomorrow"       },
    { "truely",        "truly"          },
    { "wierd",         "weird"          },
    { "bizzare",       "bizarre"        },
    { "begining",      "beginning"      },
    { "beggining",     "beginning"      },
    { "calender",      "calendar"       },
    { "liason",        "liaison"        },
    { "liaision",      "liaison"        },
    { "arguement",     "argument"       },
    { "assasinate",    "assassinate"    },
    { "assasination",  "assassination"  },
    { "athiest",       "atheist"        },
    { "batchelor",     "bachelor"       },
    { "bellweather",   "bellwether"     },
    { "buisness",      "business"       },
    { "buusiness",     "business"       },
    { "busines",       "business"       },
    { "catagory",      "category"       },
    { "cemetary",      "cemetery"       },
    { "charachter",    "character"      },
    { "charcter",      "character"      },
    { "commitee",      "committee"      },
    { "committe",      "committee"      },
    { "comittee",      "committee"      },
    { "concious",      "conscious"      },
    { "consciuos",     "conscious"      },
    { "contious",      "conscious"      },
    { "consistant",    "consistent"     },
    { "consistancy",   "consistency"    },
    { "curiousity",    "curiosity"      },
    { "dependancy",    "dependency"     },
    { "dependant",     "dependent"      },
    { "desparate",     "desperate"      },
    { "dictionairy",   "dictionary"     },
    { "dissapear",     "disappear"      },
    { "dissappear",    "disappear"      },
    { "dissapoint",    "disappoint"     },
    { "dissappoint",   "disappoint"     },
    { "ecstacy",       "ecstasy"        },
    { "embarass",      "embarrass"      },
    { "embarasment",   "embarrassment"  },
    { "embarrasment",  "embarrassment"  },
    { "emmigrate",     "emigrate"       },
    { "equiptment",    "equipment"      },
    { "excercise",     "exercise"       },
    { "exersize",      "exercise"       },
    { "expecially",    "especially"     },
    { "experiance",    "experience"     },
    { "explaination",  "explanation"    },
    { "facinating",    "fascinating"    },
    { "familier",      "familiar"       },
    { "febuary",       "february"       },
    { "Febuary",       "February"       },
    { "firey",         "fiery"          },
    { "florescent",    "fluorescent"    },
    { "foriegn",       "foreign"        },
    { "frequecy",      "frequency"      },
    { "futher",        "further"        },
    { "goverment",     "government"     },
    { "govermnet",     "government"     },
    { "gratefull",     "grateful"       },
    { "grammer",       "grammar"        },
    { "garantee",      "guarantee"      },
    { "gurantee",      "guarantee"      },
    { "happend",       "happened"       },
    { "harrass",       "harass"         },
    { "heighth",       "height"         },
    { "heirarchy",     "hierarchy"      },
    { "hierachy",      "hierarchy"      },
    { "hipocrite",     "hypocrite"      },
    { "humerous",      "humorous"       },
    { "hygeine",       "hygiene"        },
    { "ignorence",     "ignorance"      },
    { "imaginery",     "imaginary"      },
    { "immedietly",    "immediately"    },
    { "immedietaly",   "immediately"    },
    { "imediate",      "immediate"      },
    { "imediately",    "immediately"    },
    { "independance",  "independence"   },
    { "independant",   "independent"    },
    { "interupt",      "interrupt"      },
    { "judgement",     "judgment"       },
    { "knowlege",      "knowledge"      },
    { "knowlegde",     "knowledge"      },
    { "labatory",      "laboratory"     },
    { "langauge",      "language"       },
    { "lanugage",      "language"       },
    { "leauge",        "league"         },
    { "lenght",        "length"         },
    { "libary",        "library"        },
    { "litrally",      "literally"      },
    { "litterally",    "literally"      },
    { "loose",         "lose"           },
    { "manuever",      "maneuver"       },
    { "meditteranean", "mediterranean"  },
    { "memmorable",    "memorable"      },
    { "momentarilly",  "momentarily"    },
    { "neice",         "niece"          },
    { "nieghbor",      "neighbor"       },
    { "nieghbour",     "neighbour"      },
    { "ocasion",       "occasion"       },
    { "ommission",     "omission"       },
    { "oppertunity",   "opportunity"    },
    { "oppurtunity",   "opportunity"    },
    { "orignal",       "original"       },
    { "paralell",      "parallel"       },
    { "parliamant",    "parliament"     },
    { "particuarly",   "particularly"   },
    { "particulary",   "particularly"   },
    { "passtime",      "pastime"        },
    { "permenant",     "permanent"      },
    { "persistant",    "persistent"     },
    { "pharoah",       "pharaoh"        },
    { "playright",     "playwright"     },
    { "politican",     "politician"     },
    { "posession",     "possession"     },
    { "possesion",     "possession"     },
    { "preceed",       "precede"        },
    { "prefered",      "preferred"      },
    { "privalege",     "privilege"      },
    { "probalby",      "probably"       },
    { "probaly",       "probably"       },
    { "probabaly",     "probably"       },
    { "professer",     "professor"      },
    { "prominant",     "prominent"      },
    { "pronounciation","pronunciation"  },
    { "propoganda",    "propaganda"     },
    { "publically",    "publicly"       },
    { "questionaire",  "questionnaire"  },
    { "realy",         "really"         },
    { "realise",       "realize"        },
    { "reccomend",     "recommend"      },
    { "recomend",      "recommend"      },
    { "recomendation", "recommendation" },
    { "refered",       "referred"       },
    { "relevent",      "relevant"       },
    { "religous",      "religious"      },
    { "repitition",    "repetition"     },
    { "resistence",    "resistance"     },
    { "restaraunt",    "restaurant"     },
    { "revelant",      "relevant"       },
    { "sacriligious",  "sacrilegious"   },
    { "sandwitch",     "sandwich"       },
    { "sargent",       "sergeant"       },
    { "simalar",       "similar"        },
    { "similiar",      "similar"        },
    { "sincerly",      "sincerely"      },
    { "speach",        "speech"         },
    { "stationery",    "stationary"     },
    { "studing",       "studying"       },
    { "stuped",        "stupid"         },
    { "supprise",      "surprise"       },
    { "suprise",       "surprise"       },
    { "surpise",       "surprise"       },
    { "suseptable",    "susceptible"    },
    { "suseptible",    "susceptible"    },
    { "tendancy",      "tendency"       },
    { "therefor",      "therefore"      },
    { "threshhold",    "threshold"      },
    { "tounge",        "tongue"         },
    { "transfered",    "transferred"    },
    { "twelth",        "twelfth"        },
    { "tyrany",        "tyranny"        },
    { "underate",      "underrate"      },
    { "unforseen",     "unforeseen"     },
    { "uniqe",         "unique"         },
    { "unuseable",     "unusable"       },
    { "vaccuum",       "vacuum"         },
    { "vaccum",        "vacuum"         },
    { "visious",       "vicious"        },
    { "welathy",       "wealthy"        },
    { "wether",        "whether"        },
    { "whereabouths",  "whereabouts"    },
    { "writting",      "writing"        },
    { NULL,            NULL             }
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
    update_stats(app);
    update_current_line_highlight(app);
    highlight_schedule(app);
    gtk_widget_queue_draw(app->line_number_area);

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
