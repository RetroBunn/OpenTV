/*
 * sd_opentv: OpenTV as a Speech Dispatcher output module.
 *
 * Speech Dispatcher runs a module as a program of its own and talks to it on its
 * standard input and output.  libspeechd_module, which Speech Dispatcher installs for
 * modules built outside it, has the main loop and the protocol; this is what it calls
 * back: the voices there are, the settings as they change, and the text to say.  The
 * audio goes back to the server, which plays it, so there is no sound system here.
 *
 * The library speaks synchronously and hands audio over as it is made, which is the
 * "speak_sync" kind of module.  libspeechd_module reads the server's input between one
 * piece of audio and the next, so a STOP is seen at once and the callback ends the
 * utterance.
 *
 * Text comes as SSML: <speak>, the server's <mark name="..."/> at the end of each
 * sentence, and the escapes &lt; &gt; &amp;.  A client can send SSML of its own.  Marks
 * and breaks become the engine's escapes, and the other tags are left out.  ESC starts an
 * engine command, so one in the text is a space.
 *
 * Settings come as Speech Dispatcher's: a rate, pitch and volume of -100 to 100, where 0
 * is the voice's own rate and pitch and 100 is full volume, a language, a voice by name,
 * and a kind of voice (male1, female1...).
 * The library's voices are each language's seventeen, in the same roles in every
 * language, so a kind of voice is the same speaker whatever the language.  A voice asked for by
 * name in another language than the one asked for is that speaker in the language asked
 * for, as NVDA's language switching does it.
 */
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#include <spd_module_main.h>

#include "tvtts.h"

#define RATE_HZ 11025

/* Marks are numbered from 1, and kept to a byte, which every engine takes. */
#define MARK_TOP 250

static tvtts_synth *synth;
static FILE *dbg;

#define DBG(...) do { if (dbg) { fprintf(dbg, "sd_opentv: " __VA_ARGS__); \
                                 fputc('\n', dbg); fflush(dbg); } } while (0)

/* The settings as the server last sent them. */
static char *s_language, *s_voice_type, *s_voice_name;
static char *s_punctuation, *s_spelling, *s_capitals;
static int s_rate, s_pitch, s_volume = 100;

/* Whether this synth has punctuation spoken: the escape stays on until it is turned
 * off, into later utterances, and a new engine for another language begins with it
 * off. */
static int punct_on;
static const char *punct_lang;

static volatile int stop_requested, pause_requested;
static int pause_mark_sent;

/* The marks of the utterance being said, in order: the engine reports each one's
 * number as it comes to it, and they come in the order they were put in. */
static char **mark_names;
static size_t mark_count, mark_next, mark_cap;

/* ---- text ------------------------------------------------------------------- */

typedef struct {
    char  *p;
    size_t n, cap;
    int    oom;
} buf;

static void put(buf *b, const char *s, size_t n)
{
    if (b->oom)
        return;
    if (b->n + n + 1 > b->cap) {
        size_t cap = b->cap ? b->cap : 256;
        char *p;

        while (b->n + n + 1 > cap)
            cap *= 2;
        p = realloc(b->p, cap);
        if (p == NULL) {
            b->oom = 1;
            return;
        }
        b->p = p;
        b->cap = cap;
    }
    memcpy(b->p + b->n, s, n);
    b->n += n;
    b->p[b->n] = 0;
}

static void puts_(buf *b, const char *s)
{
    put(b, s, strlen(s));
}

static void put_code(buf *b, unsigned long c)
{
    char u[4];

    if (c == 0 || c > 0x10ffff || (c >= 0xd800 && c <= 0xdfff))
        return;
    if ((c < 0x20 && c != '\n' && c != '\r' && c != '\t') || c == 0x7f) {
        put(b, " ", 1);         /* ESC and its kind are the engine's own */
    } else if (c < 0x80) {
        u[0] = (char)c;
        put(b, u, 1);
    } else if (c < 0x800) {
        u[0] = (char)(0xc0 | (c >> 6));
        u[1] = (char)(0x80 | (c & 0x3f));
        put(b, u, 2);
    } else if (c < 0x10000) {
        u[0] = (char)(0xe0 | (c >> 12));
        u[1] = (char)(0x80 | ((c >> 6) & 0x3f));
        u[2] = (char)(0x80 | (c & 0x3f));
        put(b, u, 3);
    } else {
        u[0] = (char)(0xf0 | (c >> 18));
        u[1] = (char)(0x80 | ((c >> 12) & 0x3f));
        u[2] = (char)(0x80 | ((c >> 6) & 0x3f));
        u[3] = (char)(0x80 | (c & 0x3f));
        put(b, u, 4);
    }
}

/* How many bytes the UTF-8 character at s takes, at least one. */
static size_t char_len(const char *s)
{
    unsigned char c = (unsigned char)*s;
    size_t n = c < 0x80 ? 1 : c >= 0xf0 ? 4 : c >= 0xe0 ? 3 : c >= 0xc0 ? 2 : 1, i;

    for (i = 1; i < n; i++)
        if (((unsigned char)s[i] & 0xc0) != 0x80)
            return 1;
    return n;
}

static void forget_marks(void)
{
    size_t i;

    for (i = 0; i < mark_count; i++)
        free(mark_names[i]);
    mark_count = mark_next = 0;
}

/* Put a mark's escape in the text, and remember its name. */
static void add_mark(buf *b, const char *name, size_t n)
{
    char esc[16];

    if (mark_count == mark_cap) {
        size_t cap = mark_cap ? mark_cap * 2 : 16;
        char **p = realloc(mark_names, cap * sizeof *p);

        if (p == NULL) {
            b->oom = 1;
            return;
        }
        mark_names = p;
        mark_cap = cap;
    }
    mark_names[mark_count] = strndup(name, n);
    if (mark_names[mark_count] == NULL) {
        b->oom = 1;
        return;
    }
    tvtts_mark_sequence(esc, sizeof esc, (uint32_t)(mark_count % MARK_TOP + 1));
    mark_count++;
    puts_(b, esc);
}

/* The value of attribute `name` in a tag, or NULL. */
static const char *attribute(const char *tag, size_t len, const char *name, size_t *n)
{
    size_t k = strlen(name), i;

    for (i = 0; i + k < len; i++) {
        const char *p = tag + i;
        char q;
        const char *e;

        if (strncasecmp(p, name, k) != 0 || (i > 0 && !isspace((unsigned char)p[-1])))
            continue;
        p += k;
        while (p < tag + len && isspace((unsigned char)*p))
            p++;
        if (p >= tag + len || *p != '=')
            continue;
        p++;
        while (p < tag + len && isspace((unsigned char)*p))
            p++;
        if (p >= tag + len || (*p != '"' && *p != '\''))
            continue;
        q = *p++;
        e = memchr(p, q, (size_t)(tag + len - p));
        if (e == NULL)
            return NULL;
        *n = (size_t)(e - p);
        return p;
    }
    return NULL;
}

/* A <break/>, in milliseconds: its time, or its strength as SSML has them. */
static unsigned break_ms(const char *tag, size_t len)
{
    size_t n;
    const char *v = attribute(tag, len, "time", &n);

    if (v != NULL) {
        char tmp[32];
        double t;
        char *end;

        if (n >= sizeof tmp)
            return 0;
        memcpy(tmp, v, n);
        tmp[n] = 0;
        t = strtod(tmp, &end);
        if (t < 0)
            return 0;
        return (unsigned)(strncasecmp(end, "ms", 2) == 0 ? t : t * 1000);
    }
    v = attribute(tag, len, "strength", &n);
    if (v == NULL)
        return 500;
    if (n == 4 && strncmp(v, "none", 4) == 0)
        return 0;
    if (n == 7 && strncmp(v, "x-weak", 6) == 0)
        return 100;
    if (n == 4 && strncmp(v, "weak", 4) == 0)
        return 250;
    if (n == 6 && strncmp(v, "strong", 6) == 0)
        return 750;
    if (n == 8 && strncmp(v, "x-strong", 8) == 0)
        return 1200;
    return 500;
}

/*
 * SSML to the engine's text: marks and breaks to escapes, the five escapes and numbered
 * characters to characters, and every other tag left out.  `spell` puts a space after
 * every character, which is how the engine is made to name letters.
 */
static void from_ssml(buf *b, const char *s, int spell)
{
    while (*s) {
        if (*s == '<') {
            const char *e = strchr(s, '>');
            size_t len;
            const char *t;

            if (e == NULL)
                break;
            t = s + 1;
            len = (size_t)(e - t);
            if (len >= 4 && strncasecmp(t, "mark", 4) == 0 &&
                (len == 4 || isspace((unsigned char)t[4]) || t[4] == '/')) {
                size_t n;
                const char *name = attribute(t, len, "name", &n);

                if (name != NULL)
                    add_mark(b, name, n);
            } else if (len >= 5 && strncasecmp(t, "break", 5) == 0 &&
                       (len == 5 || isspace((unsigned char)t[5]) || t[5] == '/')) {
                char esc[16];
                unsigned ms = break_ms(t, len);

                if (ms > 0 && tvtts_break_sequence(esc, sizeof esc, ms) > 0)
                    puts_(b, esc);
            } else if ((len >= 1 && (t[0] == 'p' || t[0] == 's') &&
                        (len == 1 || isspace((unsigned char)t[1]) || t[1] == '/')) ||
                       (len >= 2 && t[0] == '/' && (t[1] == 'p' || t[1] == 's') &&
                        (len == 2 || isspace((unsigned char)t[2])))) {
                put(b, " ", 1);         /* a paragraph or a sentence ends a word */
            }
            s = e + 1;
        } else if (*s == '&') {
            const char *e = strchr(s, ';');
            unsigned long c = 0;

            if (e != NULL && e - s <= 10) {
                if (s[1] == '#')
                    c = (s[2] == 'x' || s[2] == 'X') ? strtoul(s + 3, NULL, 16)
                                                     : strtoul(s + 2, NULL, 10);
                else if (strncmp(s + 1, "lt;", 3) == 0)
                    c = '<';
                else if (strncmp(s + 1, "gt;", 3) == 0)
                    c = '>';
                else if (strncmp(s + 1, "amp;", 4) == 0)
                    c = '&';
                else if (strncmp(s + 1, "quot;", 5) == 0)
                    c = '"';
                else if (strncmp(s + 1, "apos;", 5) == 0)
                    c = '\'';
            }
            if (c != 0) {
                put_code(b, c);
                s = e + 1;
            } else {
                put(b, "&", 1);
                s++;
            }
            if (spell)
                put(b, " ", 1);
        } else {
            size_t n = char_len(s);

            if (n == 1)
                put_code(b, (unsigned char)*s);
            else
                put(b, s, n);
            if (spell && !isspace((unsigned char)*s))
                put(b, " ", 1);
            s += n;
        }
    }
}

/* Text that is not SSML, as a character or a key comes: as it is, but for the
 * control characters. */
static void put_plain(buf *b, const char *s)
{
    while (*s) {
        size_t n = char_len(s);

        if (n == 1)
            put_code(b, (unsigned char)*s);
        else
            put(b, s, n);
        s += n;
    }
}

/* ---- languages and voices --------------------------------------------------- */

/* The library's languages, and what Speech Dispatcher calls each. */
static const struct {
    const char *code, *locale, *capital, *space;
} langs[] = {
    { "en",    "en-US", "capital",   "space" },
    { "de",    "de-DE", "gro\xc3\x9f", "Leerzeichen" },
    { "fr",    "fr-FR", "majuscule", "espace" },
    { "es",    "es-MX", "may\xc3\xba" "scula", "espacio" },
    { "it",    "it-IT", "maiuscola", "spazio" },
    { "en-GB", "en-GB", "capital",   "space" },
    { "zh",    "zh-CN", "\xe5\xa4\xa7\xe5\x86\x99", "\xe7\xa9\xba\xe6\xa0\xbc" },
};
#define NLANGS (int)(sizeof langs / sizeof langs[0])

static int lang_row(const char *code)
{
    int i;

    for (i = 0; i < NLANGS; i++)
        if (code != NULL && strcmp(langs[i].code, code) == 0)
            return i;
    return 0;
}

/* The library's language for one Speech Dispatcher asks for, or NULL for one it has
 * not got: "en-GB" and "en-UK" are British, any other English American. */
static const char *our_language(const char *asked)
{
    char root[8];
    size_t i;
    const char *region;

    if (asked == NULL || *asked == 0 || strcasecmp(asked, "NULL") == 0)
        return NULL;
    for (i = 0; i + 1 < sizeof root && asked[i] && asked[i] != '-' && asked[i] != '_'; i++)
        root[i] = (char)tolower((unsigned char)asked[i]);
    root[i] = 0;
    region = asked[i] ? asked + i + 1 : "";
    if (strcmp(root, "en") == 0)
        return (strncasecmp(region, "gb", 2) == 0 || strncasecmp(region, "uk", 2) == 0)
               ? "en-GB" : "en";
    if (strcmp(root, "cmn") == 0)
        return "zh";
    for (i = 0; i < (size_t)NLANGS; i++)
        if (strcmp(root, langs[i].code) == 0)
            return langs[i].code;
    return NULL;
}

/* The first voice of a language, and how many it has. */
static int first_voice(const char *lang, int *count)
{
    int i, first = -1, n = 0;

    for (i = 0; i < tvtts_voice_count(); i++)
        if (strcmp(tvtts_voice_language(i), lang) == 0) {
            if (first < 0)
                first = i;
            n++;
        }
    if (count)
        *count = n;
    return first;
}

/*
 * Which voice of a language a kind of voice is.  The roles are the same in every
 * language: the last two of the ten Centigram had are women, the eleventh is a man, and
 * of the six after him, who are Kit, Harry, Johnny, Rita, Timmy and Wendy in American
 * English, the fourth and the last are women.  A child is the highest of either.
 */
static int role(const char *kind, int first, int n)
{
    int i, best = -1, r = 0;

    if (kind == NULL || n <= 0)
        return 0;
    if (strcasecmp(kind, "male2") == 0)
        r = 1;
    else if (strcasecmp(kind, "male3") == 0)
        r = 2;
    else if (strcasecmp(kind, "female1") == 0 || strcasecmp(kind, "female3") == 0)
        r = 8;
    else if (strcasecmp(kind, "female2") == 0)
        r = 9;
    else if (strcasecmp(kind, "child_female") == 0 || strcasecmp(kind, "child_male") == 0) {
        int girl = strcasecmp(kind, "child_female") == 0;

        for (i = 0; i < n; i++) {
            int woman = i == 8 || i == 9 || i == 14 || i == 16;

            if (woman == girl &&
                (best < 0 || tvtts_voice_pitch(first + i) > tvtts_voice_pitch(first + best)))
                best = i;
        }
        r = best < 0 ? 0 : best;
    }
    return r < n ? r : 0;
}

static int voice_named(const char *name, const char *lang)
{
    int i;

    for (i = 0; i < tvtts_voice_count(); i++)
        if (strcasecmp(tvtts_voice_name(i), name) == 0 &&
            (lang == NULL || strcmp(tvtts_voice_language(i), lang) == 0))
            return i;
    return -1;
}

/* The voice to speak in, from the language, the name and the kind of voice. */
static int choose_voice(void)
{
    const char *lang = our_language(s_language);
    int first, n;

    if (s_voice_name != NULL && *s_voice_name && strcasecmp(s_voice_name, "NULL") != 0) {
        int v = lang ? voice_named(s_voice_name, lang) : -1;

        if (v >= 0)
            return v;
        v = voice_named(s_voice_name, NULL);
        if (v >= 0) {
            const char *its = tvtts_voice_language(v);
            int local;

            if (lang == NULL || strcmp(its, lang) == 0)
                return v;
            /* the same speaker in the language asked for */
            local = v - first_voice(its, NULL);
            first = first_voice(lang, &n);
            return first + (local < n ? local : 0);
        }
    }
    if (lang == NULL)
        lang = "en";
    first = first_voice(lang, &n);
    if (first < 0)
        return 0;
    return first + role(s_voice_type, first, n);
}

/* A speed of -100 to 100 as a rate, as NVDA's slider has it: 0 is the voice's own,
 * and the ends are a third of it and five times it, evenly in between by ratio. */
static int rate_of(int voice, int rate)
{
    double end = rate < 0 ? 1.0 / 3.0 : 5.0;
    int r = rate < -100 ? -100 : rate > 100 ? 100 : rate;
    int permille = (int)lround(1000.0 * pow(end, abs(r) / 100.0));
    int wpm = tvtts_rate_of_speed(voice, permille);

    return wpm > 0 ? wpm : tvtts_voice_rate(voice);
}

/* A pitch of -100 to 100 from the voice's own, by ratio: the ends are a little more
 * than three times higher and lower. */
static int pitch_of(int voice, int pitch, double times)
{
    int p = pitch < -100 ? -100 : pitch > 100 ? 100 : pitch;
    long v = lround(tvtts_voice_pitch(voice) * pow(10.0, p / 200.0) * times);

    return v < TVTTS_PITCH_MIN ? TVTTS_PITCH_MIN : v > TVTTS_PITCH_MAX ? TVTTS_PITCH_MAX
                                                                      : (int)v;
}

/* Voice, rate, pitch and volume, for the next utterance. */
static int prepare(double pitch_times)
{
    int v = choose_voice(), vol;

    tvtts_set_voice(synth, v);
    if (tvtts_get_language(synth) != punct_lang) {
        punct_lang = tvtts_get_language(synth);
        punct_on = 0;
    }
    tvtts_set_rate(synth, rate_of(v, s_rate));
    tvtts_set_pitch(synth, pitch_of(v, s_pitch, pitch_times));
    vol = s_volume < -100 ? -100 : s_volume > 100 ? 100 : s_volume;
    tvtts_set_volume(synth, (uint32_t)((vol + 100) * 0xffffL / 200));
    DBG("voice %d %s (%s), rate %d, pitch %d", v, tvtts_voice_name(v),
        tvtts_get_language(synth), tvtts_get_rate(synth), tvtts_get_pitch(synth));
    return v;
}

static void punctuation(buf *b, int on)
{
    char esc[16];

    if (on != punct_on && tvtts_punctuation_sequence(esc, sizeof esc, on) > 0) {
        puts_(b, esc);
        punct_on = on;
    }
}

static int is_on(const char *v)
{
    return v != NULL && (strcasecmp(v, "on") == 0 || strcmp(v, "1") == 0);
}

/* ---- keys ------------------------------------------------------------------- */

/* A key's name as Speech Dispatcher gives it -- "a", "shift_a", "control_alt_delete",
 * "kp-enter" -- as words. */
static void key_words(buf *b, const char *key)
{
    static const struct { const char *name, *words; } names[] = {
        { "kp-enter", "keypad enter" }, { "kp-*", "keypad star" },
        { "kp-+", "keypad plus" }, { "kp--", "keypad minus" }, { "kp-.", "keypad dot" },
        { "kp-/", "keypad slash" }, { "prior", "page up" }, { "next", "page down" },
        { "num-lock", "num lock" }, { "scroll-lock", "scroll lock" },
        { "caps-lock", "caps lock" }, { "double-quote", "double quote" },
        { "underscore", "underscore" }, { "space", "space" },
    };
    const char *p = key;

    if (char_len(key) == strlen(key)) {         /* one character */
        put(b, key, strlen(key));
        return;
    }
    while (*p) {
        const char *e = strchr(p, '_');
        size_t n = e ? (size_t)(e - p) : strlen(p), i;
        int done = 0;

        if (n == 0) {                            /* "_" itself */
            puts_(b, "underscore");
            n = 1;
        }
        for (i = 0; i < sizeof names / sizeof names[0] && !done; i++)
            if (strlen(names[i].name) == n && strncmp(names[i].name, p, n) == 0) {
                puts_(b, names[i].words);
                done = 1;
            }
        if (!done && n > 3 && strncmp(p, "kp-", 3) == 0) {
            puts_(b, "keypad ");
            put(b, p + 3, n - 3);
            done = 1;
        }
        if (!done)
            put(b, p, n);
        p += n;
        if (*p == '_') {
            p++;
            if (*p)
                put(b, " ", 1);
        }
    }
}

/* ---- speaking ----------------------------------------------------------------- */

static int on_event(const tvtts_event *ev, void *user)
{
    (void)user;
    if (ev->type == TVTTS_AUDIO && ev->count > 0) {
        static const uint16_t one = 1;
        AudioTrack track;

        memset(&track, 0, sizeof track);
        track.bits = 16;
        track.num_channels = 1;
        track.sample_rate = RATE_HZ;
        track.num_samples = (int)ev->count;
        track.samples = (short *)ev->samples;
        module_tts_output_server(&track, *(const uint8_t *)&one ? SPD_AUDIO_LE
                                                                : SPD_AUDIO_BE);
    } else if (ev->type == TVTTS_MARK) {
        size_t i;

        /* the next mark that has this number: they come in order */
        for (i = mark_next; i < mark_count; i++)
            if (i % MARK_TOP + 1 == ev->mark)
                break;
        if (i < mark_count) {
            mark_next = i + 1;
            module_report_index_mark(mark_names[i]);
            /* A pause ends at the next of the server's own marks, which is where it
             * will go on from. */
            if (pause_requested && strncmp(mark_names[i], "__spd_", 6) == 0) {
                pause_mark_sent = 1;
                return 1;
            }
        }
    }
    return stop_requested || (pause_requested && pause_mark_sent);
}

void module_speak_sync(const char *data, size_t bytes, SPDMessageType msgtype)
{
    buf b = { NULL, 0, 0, 0 };
    double times = 1.0;
    int row;

    (void)bytes;
    stop_requested = pause_requested = 0;
    pause_mark_sent = 0;
    forget_marks();
    DBG("speak %d: %s", (int)msgtype, data);

    if (msgtype == SPD_MSGTYPE_CHAR) {
        /* a capital raised, if that is how capitals are to be told */
        size_t n = char_len(data);

        if (n == 1 && isupper((unsigned char)data[0]) && s_capitals != NULL &&
            strcasecmp(s_capitals, "icon") == 0)
            times = 1.3;
    }
    prepare(times);
    row = lang_row(tvtts_get_language(synth));

    switch (msgtype) {
    case SPD_MSGTYPE_TEXT: {
        const char *p = s_punctuation;

        punctuation(&b, p != NULL && (strcasecmp(p, "all") == 0 || strcasecmp(p, "most") == 0));
        from_ssml(&b, data, is_on(s_spelling));
        break;
    }
    case SPD_MSGTYPE_CHAR:
        /* A letter on its own is named.  Punctuation is said, so that a full stop is. */
        punctuation(&b, 1);
        if (strcmp(data, " ") == 0) {
            puts_(&b, langs[row].space);
        } else {
            if (char_len(data) == 1 && isupper((unsigned char)data[0]) && s_capitals != NULL &&
                strcasecmp(s_capitals, "spell") == 0) {
                puts_(&b, langs[row].capital);
                put(&b, " ", 1);
            }
            put_plain(&b, data);
        }
        break;
    case SPD_MSGTYPE_KEY:
        punctuation(&b, 1);
        key_words(&b, data);
        break;
    case SPD_MSGTYPE_SOUND_ICON:
        /* The server plays it: it is reported, and there is nothing to say. */
        module_speak_ok();
        module_report_event_begin();
        module_report_icon(data);
        module_report_event_end();
        return;
    default:
        break;
    }

    if (b.oom) {
        free(b.p);
        module_speak_error();
        return;
    }
    module_speak_ok();
    module_report_event_begin();
    if (b.p != NULL)
        tvtts_speak_utf8(synth, b.p, on_event, NULL);
    free(b.p);

    if (pause_requested)
        module_report_event_pause();
    else if (stop_requested)
        module_report_event_stop();
    else
        module_report_event_end();
}

/* ---- what libspeechd_module asks of a module ------------------------------------ */

int module_config(const char *configfile)
{
    (void)configfile;           /* there is nothing to configure */
    return 0;
}

int module_init(char **msg)
{
    char text[128];

    synth = tvtts_create(RATE_HZ);
    if (synth == NULL) {
        *msg = strdup("OpenTV could not make a synthesiser");
        return -1;
    }
    module_audio_set_server();
    snprintf(text, sizeof text, "OpenTV, %d voices in %d languages", tvtts_voice_count(),
             tvtts_language_count());
    *msg = strdup(text);
    return 0;
}

SPDVoice **module_list_voices(void)
{
    static SPDVoice **list;
    int n = tvtts_voice_count(), i;

    if (list != NULL)
        return list;
    list = calloc((size_t)n + 1, sizeof *list);
    if (list == NULL)
        return NULL;
    for (i = 0; i < n; i++) {
        list[i] = calloc(1, sizeof *list[i]);
        if (list[i] == NULL)
            return NULL;
        list[i]->name = strdup(tvtts_voice_name(i));
        list[i]->language = strdup(langs[lang_row(tvtts_voice_language(i))].locale);
        list[i]->variant = NULL;
    }
    return list;
}

static void keep(char **where, const char *val)
{
    free(*where);
    *where = strdup(val);
}

int module_set(const char *var, const char *val)
{
    DBG("set %s=%s", var, val);
    if (strcmp(var, "rate") == 0)
        s_rate = atoi(val);
    else if (strcmp(var, "pitch") == 0)
        s_pitch = atoi(val);
    else if (strcmp(var, "volume") == 0)
        s_volume = atoi(val);
    else if (strcmp(var, "language") == 0)
        keep(&s_language, val);
    else if (strcmp(var, "voice") == 0)
        keep(&s_voice_type, val);
    else if (strcmp(var, "synthesis_voice") == 0)
        keep(&s_voice_name, val);
    else if (strcmp(var, "punctuation_mode") == 0)
        keep(&s_punctuation, val);
    else if (strcmp(var, "spelling_mode") == 0)
        keep(&s_spelling, val);
    else if (strcmp(var, "cap_let_recogn") == 0)
        keep(&s_capitals, val);
    /* pitch_range, and anything later versions send: there is nothing to do with them */
    return 0;
}

int module_audio_set(const char *var, const char *val)
{
    return strcmp(var, "audio_output_method") == 0 && strcmp(val, "server") == 0 ? 0 : -1;
}

int module_audio_init(char **status)
{
    *status = NULL;
    return 0;
}

int module_loglevel_set(const char *var, const char *val)
{
    (void)var;
    (void)val;
    return 0;
}

int module_debug(int enable, const char *file)
{
    if (dbg != NULL) {
        fclose(dbg);
        dbg = NULL;
    }
    if (enable) {
        dbg = fopen(file, "a");
        if (dbg == NULL)
            return -1;
    }
    return 0;
}

int module_loop(void)
{
    return module_process(STDIN_FILENO, 1);
}

int module_stop(void)
{
    stop_requested = 1;
    return 0;
}

size_t module_pause(void)
{
    pause_requested = 1;
    return 0;
}

int module_close(void)
{
    if (synth != NULL)
        tvtts_destroy(synth);
    synth = NULL;
    forget_marks();
    free(mark_names);
    mark_names = NULL;
    mark_cap = 0;
    return 0;
}
