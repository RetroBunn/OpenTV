/*
 * What a person has chosen for the SAPI voices: see settings.h.
 *
 * All of it is read inside whatever program is speaking, so nothing here trusts what it
 * finds.  A value of the wrong type or length is as if it were not there, and a setting
 * out of its range is taken to the end of it.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "settings.h"

#define VOICES_KEY  TV_USER_KEY L"\\Voices"

/* The dictionary, at the most: more than TV_WORDS_MAX words of any likely length. */
#define DICT_BYTES  (8u * 1024u * 1024u)

/* ---- the registry -------------------------------------------------------- */

static int get_dword(HKEY k, const WCHAR *name, DWORD *out)
{
    DWORD type = 0, size = sizeof *out;

    return RegQueryValueExW(k, name, NULL, &type, (BYTE *)out, &size) == ERROR_SUCCESS
        && type == REG_DWORD && size == sizeof *out;
}

static LONG put_dword(HKEY k, const WCHAR *name, DWORD v)
{
    return RegSetValueExW(k, name, 0, REG_DWORD, (const BYTE *)&v, sizeof v);
}

/* A string of up to cap - 1 characters; 0 if there is none or it is longer. */
static int get_string(HKEY k, const WCHAR *name, WCHAR *out, int cap)
{
    DWORD type = 0, size = (DWORD)(cap - 1) * sizeof(WCHAR);

    out[0] = 0;
    if (RegQueryValueExW(k, name, NULL, &type, (BYTE *)out, &size) != ERROR_SUCCESS
        || type != REG_SZ) {
        out[0] = 0;
        return 0;
    }
    out[size / sizeof(WCHAR)] = 0;
    return 1;
}

static LONG put_string(HKEY k, const WCHAR *name, const WCHAR *v)
{
    return RegSetValueExW(k, name, 0, REG_SZ, (const BYTE *)v,
                          (DWORD)((wcslen(v) + 1) * sizeof(WCHAR)));
}

static LONG user_key(REGSAM access, HKEY *k)
{
    if (access == KEY_READ)
        return RegOpenKeyExW(HKEY_CURRENT_USER, TV_USER_KEY, 0, KEY_READ, k);
    return RegCreateKeyExW(HKEY_CURRENT_USER, TV_USER_KEY, 0, NULL, 0, access, NULL, k, NULL);
}

/* Say that something has changed, once it has. */
static LONG changed(LONG rc)
{
    HKEY k;
    DWORD n = 0;

    if (rc != ERROR_SUCCESS)
        return rc;
    rc = user_key(KEY_READ | KEY_WRITE, &k);
    if (rc == ERROR_SUCCESS) {
        get_dword(k, L"Changed", &n);
        rc = put_dword(k, L"Changed", n + 1);
        RegCloseKey(k);
    }
    return rc;
}

uint32_t tv_settings_changed(void)
{
    HKEY k;
    DWORD n = 0;

    if (user_key(KEY_READ, &k) == ERROR_SUCCESS) {
        get_dword(k, L"Changed", &n);
        RegCloseKey(k);
    }
    return n;
}

int tv_settings_rate(void)
{
    HKEY k;
    DWORD hz = 0;
    int i;

    if (user_key(KEY_READ, &k) == ERROR_SUCCESS) {
        get_dword(k, L"SampleRate", &hz);
        RegCloseKey(k);
    }
    for (i = 0; i < TV_RATES; i++)
        if (hz != 0 && tvtts_sample_rate_hz(i) == hz)
            return i;
    return TV_RATE_DEFAULT;
}

LONG tv_settings_put_rate(int which)
{
    HKEY k;
    LONG rc = user_key(KEY_WRITE, &k);

    if (rc != ERROR_SUCCESS)
        return rc;
    rc = put_dword(k, L"SampleRate", tvtts_sample_rate_hz(which));
    RegCloseKey(k);
    return changed(rc);
}

/* ---- voices -------------------------------------------------------------- */

void tv_base_of(int voice, char *out, int cap)
{
    const char *code = tvtts_voice_language(voice);
    int first = voice, n;

    out[0] = 0;
    if (code == NULL || (int)strlen(code) + 6 > cap)
        return;
    while (first > 0 && strcmp(tvtts_voice_language(first - 1), code) == 0)
        first--;
    n = voice - first;
    strcpy(out, code);
    strcat(out, ":");
    out += strlen(out);
    if (n >= 100)
        *out++ = (char)('0' + n / 100 % 10);
    if (n >= 10)
        *out++ = (char)('0' + n / 10 % 10);
    *out++ = (char)('0' + n % 10);
    *out = 0;
}

int tv_voice_of_base(const char *base)
{
    char got[24];
    int i, n = tvtts_voice_count();

    for (i = 0; i < n; i++) {
        tv_base_of(i, got, sizeof got);
        if (strcmp(got, base) == 0)
            return i;
    }
    return -1;
}

static int param_count(void)
{
    int n = tvtts_voice_param_count();

    return n < TV_VALUES_MAX ? n : TV_VALUES_MAX;
}

void tv_voice_defaults(int like, int32_t *values)
{
    memset(values, 0, TV_VALUES_MAX * sizeof *values);
    tvtts_get_voice_params(like, values, param_count());
}

static int unprintable(WCHAR c)
{
    return c < 0x20 || (c >= 0x7f && c < 0xa0) || c == 0xad
        || (c >= 0x200b && c <= 0x200f) || (c >= 0x2028 && c <= 0x202e)
        || (c >= 0x2060 && c <= 0x206f) || c == 0xfeff || c >= 0xfff0;
}

static int spacey(WCHAR c)
{
    return c == ' ' || c == 0xa0 || (c >= 0x2000 && c <= 0x200a) || c == 0x202f
        || c == 0x3000 || c == '\t' || c == '\n' || c == '\r';
}

/* One line of text of up to `max` characters, with single spaces and none at the ends. */
static int clean(const WCHAR *in, WCHAR *out, int max)
{
    int n = 0, i;

    for (i = 0; in[i] != 0; i++) {
        WCHAR c = in[i];
        int high = c >= 0xd800 && c < 0xdc00 && in[i + 1] >= 0xdc00 && in[i + 1] < 0xe000;

        if (!high && (unprintable(c) || spacey(c) || (c >= 0xd800 && c < 0xe000)))
            c = ' ';
        if (c == ' ' && (n == 0 || out[n - 1] == ' '))
            continue;
        if (n + 1 + high > max)
            break;
        out[n++] = c;
        if (high)
            out[n++] = in[++i];
    }
    while (n > 0 && out[n - 1] == ' ')
        n--;
    out[n] = 0;
    return n;
}

int tv_clean_name(const WCHAR *in, WCHAR *out)
{
    return clean(in, out, TV_NAME_MAX) > 0;
}

/* Voices\<number>, or a key in it. */
static void voice_key(WCHAR *out, int number, const WCHAR *in)
{
    WCHAR digits[12];
    int n = 11;

    digits[n] = 0;
    do {
        digits[--n] = (WCHAR)('0' + number % 10);
        number /= 10;
    } while (number > 0);
    wcscpy(out, VOICES_KEY L"\\");
    wcscat(out, digits + n);
    wcscat(out, in);
}

/* The number a key is named with, or 0 for a name that is not one. */
static int key_number(const WCHAR *s)
{
    int n = 0;

    if (*s == '0' || *s == 0)
        return 0;
    for (; *s; s++) {
        if (*s < '0' || *s > '9' || n > 99999999)
            return 0;
        n = n * 10 + (*s - '0');
    }
    return n;
}

/* The base's number, for a voice there is; -1 if not. */
static int voice_base(int number)
{
    WCHAR path[64], wide[24];
    char base[24];
    HKEY k;
    int i = 0, ok;

    voice_key(path, number, L"");
    if (RegOpenKeyExW(HKEY_CURRENT_USER, path, 0, KEY_READ, &k) != ERROR_SUCCESS)
        return -1;
    ok = get_string(k, L"Base", wide, 24);
    RegCloseKey(k);
    if (!ok)
        return -1;
    do {
        if (wide[i] > 0x7e)
            return -1;
        base[i] = (char)wide[i];
    } while (wide[i++] != 0);
    return tv_voice_of_base(base);
}

static int by_number(const void *a, const void *b)
{
    int x = *(const int *)a, y = *(const int *)b;

    return x < y ? -1 : x > y;
}

/* Every number in use, the voices that cannot be read included. */
static int every_voice(int *numbers, int max)
{
    WCHAR name[32];
    HKEY k;
    DWORD i, size;
    LONG rc;
    int n = 0, number;

    if (RegOpenKeyExW(HKEY_CURRENT_USER, VOICES_KEY, 0, KEY_READ, &k) != ERROR_SUCCESS)
        return 0;
    for (i = 0; n < max; i++) {
        size = 32;
        rc = RegEnumKeyExW(k, i, name, &size, NULL, NULL, NULL, NULL);
        if (rc == ERROR_MORE_DATA)
            continue;                   /* a name too long to be a number */
        if (rc != ERROR_SUCCESS)
            break;
        number = key_number(name);
        if (number > 0)
            numbers[n++] = number;
    }
    RegCloseKey(k);
    qsort(numbers, (size_t)n, sizeof *numbers, by_number);
    return n;
}

int tv_voices(int *numbers, int max)
{
    int n = every_voice(numbers, max), i, kept = 0;

    for (i = 0; i < n; i++)
        if (voice_base(numbers[i]) >= 0)
            numbers[kept++] = numbers[i];
    return kept;
}

static int within(int i, int32_t v)
{
    const tvtts_voice_param_info *p = tvtts_voice_param(i);

    return v < p->min ? p->min : v > p->max ? p->max : v;
}

int tv_voice_read(int number, TvCustom *v)
{
    WCHAR path[64], name[512], key[32];
    HKEY k;
    DWORD x;
    int i, j, ok;

    v->number = number;
    v->like = voice_base(number);
    if (v->like < 0)
        return 0;
    voice_key(path, number, L"");
    if (RegOpenKeyExW(HKEY_CURRENT_USER, path, 0, KEY_READ, &k) != ERROR_SUCCESS)
        return 0;
    ok = get_string(k, L"Name", name, 512) && tv_clean_name(name, v->name);
    RegCloseKey(k);
    if (!ok)
        return 0;

    tv_voice_defaults(v->like, v->values);
    voice_key(path, number, L"\\Settings");
    if (RegOpenKeyExW(HKEY_CURRENT_USER, path, 0, KEY_READ, &k) != ERROR_SUCCESS)
        return 1;                       /* nothing in it is different */
    for (i = 0; i < param_count(); i++) {
        const char *c = tvtts_voice_param(i)->key;

        for (j = 0; j < 31 && c[j]; j++)
            key[j] = (WCHAR)c[j];
        key[j] = 0;
        if (get_dword(k, key, &x))
            v->values[i] = within(i, (int32_t)x);
    }
    RegCloseKey(k);
    return 1;
}

/* The number for a new voice: one that none has had. */
static int next_number(void)
{
    static int numbers[TV_VOICES_MAX];
    int n = every_voice(numbers, TV_VOICES_MAX), next = n > 0 ? numbers[n - 1] + 1 : 1;
    HKEY k;
    DWORD kept = 0;

    if (user_key(KEY_READ, &k) == ERROR_SUCCESS) {
        get_dword(k, L"NextVoice", &kept);
        RegCloseKey(k);
    }
    return kept > (DWORD)next && kept < 99999999 ? (int)kept : next;
}

LONG tv_voice_write(TvCustom *v)
{
    WCHAR path[64], wide[24], key[32];
    char base[24];
    int32_t was[TV_VALUES_MAX];
    HKEY k, s;
    LONG rc;
    int i, j, fresh = v->number <= 0;

    tv_base_of(v->like, base, sizeof base);
    if (base[0] == 0)
        return ERROR_INVALID_PARAMETER;
    for (i = 0; (wide[i] = (WCHAR)base[i]) != 0; i++)
        ;
    if (fresh) {
        v->number = next_number();
        rc = user_key(KEY_WRITE, &k);
        if (rc == ERROR_SUCCESS) {
            rc = put_dword(k, L"NextVoice", (DWORD)v->number + 1);
            RegCloseKey(k);
        }
        if (rc != ERROR_SUCCESS) {
            v->number = 0;
            return rc;
        }
    }
    voice_key(path, v->number, L"");
    rc = RegCreateKeyExW(HKEY_CURRENT_USER, path, 0, NULL, 0, KEY_READ | KEY_WRITE, NULL,
                         &k, NULL);
    if (rc != ERROR_SUCCESS) {
        if (fresh)
            v->number = 0;
        return rc;
    }
    tv_voice_defaults(v->like, was);
    rc = put_string(k, L"Name", v->name);
    if (rc == ERROR_SUCCESS)
        rc = put_string(k, L"Base", wide);
    if (rc == ERROR_SUCCESS)
        rc = RegCreateKeyExW(k, L"Settings", 0, NULL, 0, KEY_READ | KEY_WRITE, NULL, &s, NULL);
    if (rc == ERROR_SUCCESS) {
        for (i = 0; i < param_count() && rc == ERROR_SUCCESS; i++) {
            const char *c = tvtts_voice_param(i)->key;
            int32_t x = within(i, v->values[i]);

            for (j = 0; j < 31 && c[j]; j++)
                key[j] = (WCHAR)c[j];
            key[j] = 0;
            if (x != was[i])
                rc = put_dword(s, key, (DWORD)x);
            else
                RegDeleteValueW(s, key);
        }
        RegCloseKey(s);
    }
    RegCloseKey(k);
    if (rc != ERROR_SUCCESS && fresh) {
        RegDeleteTreeW(HKEY_CURRENT_USER, path);
        v->number = 0;
    }
    return changed(rc);
}

LONG tv_voice_delete(int number)
{
    WCHAR path[64];

    voice_key(path, number, L"");
    return changed(RegDeleteTreeW(HKEY_CURRENT_USER, path));
}

/* ---- the dictionary: keeping it ------------------------------------------ */

void tv_dict_free(TvDict *d)
{
    int i;

    for (i = 0; i < d->n; i++) {
        free(d->w[i].word);
        free(d->w[i].say);
        free(d->w[i].fold);
    }
    free(d->w);
    memset(d, 0, sizeof *d);
}

int tv_phonemes_in(const char *lang)
{
    return strcmp(lang, "en") == 0 || strcmp(lang, "en-GB") == 0;
}

int tv_phonemes_ok(const WCHAR *say)
{
    for (; *say; say++)
        if (!(*say >= 'A' && *say <= 'Z') && !(*say >= 'a' && *say <= 'z')
            && wcschr(L"12345@|~&% .,?!", *say) == NULL)
            return 0;
    return 1;
}

int tv_dict_put(TvDict *d, int at, const char *lang, unsigned flags,
                const WCHAR *word, const WCHAR *say)
{
    WCHAR w[TV_WORD_MAX + 1], s[TV_SAY_MAX + 1];
    TvWord x;

    if (clean(word, w, TV_WORD_MAX) == 0 || clean(say, s, TV_SAY_MAX) == 0
        || lang[0] == 0 || strlen(lang) >= sizeof x.lang)
        return -1;
    if ((flags & TV_W_PHONEMES) && (!tv_phonemes_in(lang) || !tv_phonemes_ok(s)))
        return -1;
    if (at < 0 && d->n >= TV_WORDS_MAX)
        return -1;
    if (at < 0 && d->n == d->cap) {
        int cap = d->cap ? d->cap * 2 : 32;
        TvWord *p = (TvWord *)realloc(d->w, (size_t)cap * sizeof *p);

        if (p == NULL)
            return -1;
        d->w = p;
        d->cap = cap;
    }
    memset(&x, 0, sizeof x);
    strcpy(x.lang, lang);
    x.flags = flags & (TV_W_PHONEMES | TV_W_CASE);
    x.word = _wcsdup(w);
    x.say = _wcsdup(s);
    x.fold = _wcsdup(w);
    if (x.word == NULL || x.say == NULL || x.fold == NULL) {
        free(x.word);
        free(x.say);
        free(x.fold);
        return -1;
    }
    x.len = (int)wcslen(x.fold);
    CharLowerBuffW(x.fold, (DWORD)x.len);
    if (at < 0) {
        at = d->n++;
    } else {
        free(d->w[at].word);
        free(d->w[at].say);
        free(d->w[at].fold);
    }
    d->w[at] = x;
    return at;
}

void tv_dict_remove(TvDict *d, int at)
{
    free(d->w[at].word);
    free(d->w[at].say);
    free(d->w[at].fold);
    d->n--;
    memmove(d->w + at, d->w + at + 1, (size_t)(d->n - at) * sizeof *d->w);
}

int tv_dict_find(const TvDict *d, const char *lang, unsigned flags, const WCHAR *word)
{
    WCHAR w[TV_WORD_MAX + 1];
    int i, n = clean(word, w, TV_WORD_MAX), cased = (flags & TV_W_CASE) != 0;

    if (!cased)
        CharLowerBuffW(w, (DWORD)n);
    for (i = 0; i < d->n; i++) {
        const TvWord *x = &d->w[i];

        if (strcmp(x->lang, lang) == 0 && ((x->flags & TV_W_CASE) != 0) == cased
            && wcscmp(cased ? x->word : x->fold, w) == 0)
            return i;
    }
    return -1;
}

/* One line of the dictionary, which is spoilt in the reading. */
static void dict_line(TvDict *d, WCHAR *line)
{
    WCHAR *part[4], *p = line;
    char lang[12];
    unsigned flags = 0;
    int i;

    for (i = 0; i < 4; i++) {
        part[i] = p;
        while (*p && *p != '\t')
            p++;
        if (*p == 0 && i < 3)
            return;
        if (*p)
            *p++ = 0;
    }
    for (i = 0; i < 11 && part[0][i]; i++) {
        if (part[0][i] > 0x7e)
            return;
        lang[i] = (char)part[0][i];
    }
    if (part[0][i])
        return;
    lang[i] = 0;
    for (p = part[1]; *p >= '0' && *p <= '9' && flags < 1000; p++)
        flags = flags * 10 + (unsigned)(*p - '0');
    tv_dict_put(d, -1, lang, flags, part[2], part[3]);
}

int tv_dict_load(TvDict *d)
{
    HKEY k;
    DWORD type = 0, size = 0, n, i;
    WCHAR *all;

    memset(d, 0, sizeof *d);
    if (user_key(KEY_READ, &k) != ERROR_SUCCESS)
        return 1;
    if (RegQueryValueExW(k, L"Dictionary", NULL, &type, NULL, &size) != ERROR_SUCCESS
        || type != REG_MULTI_SZ || size == 0 || size > DICT_BYTES) {
        RegCloseKey(k);
        return 1;
    }
    size += 256;                        /* it may have grown a little since */
    all = (WCHAR *)malloc(size + 2 * sizeof(WCHAR));
    if (all == NULL) {
        RegCloseKey(k);
        return 0;
    }
    if (RegQueryValueExW(k, L"Dictionary", NULL, &type, (BYTE *)all, &size) == ERROR_SUCCESS
        && type == REG_MULTI_SZ) {
        n = size / sizeof(WCHAR);
        all[n] = all[n + 1] = 0;
        for (i = 0; i < n && all[i]; ) {
            DWORD len = (DWORD)wcslen(all + i);

            dict_line(d, all + i);
            i += len + 1;
        }
    }
    free(all);
    RegCloseKey(k);
    return 1;
}

LONG tv_dict_save(const TvDict *d)
{
    size_t cap = 2, n = 0;
    WCHAR *all, num[2] = { 0, 0 };
    HKEY k;
    LONG rc;
    int i, j;

    for (i = 0; i < d->n; i++)
        cap += strlen(d->w[i].lang) + wcslen(d->w[i].word) + wcslen(d->w[i].say) + 5;
    if (cap * sizeof(WCHAR) > DICT_BYTES)
        return ERROR_NOT_ENOUGH_QUOTA;
    all = (WCHAR *)malloc(cap * sizeof(WCHAR));
    if (all == NULL)
        return ERROR_NOT_ENOUGH_MEMORY;
    for (i = 0; i < d->n; i++) {
        const TvWord *w = &d->w[i];

        for (j = 0; w->lang[j]; j++)
            all[n++] = (WCHAR)w->lang[j];
        num[0] = (WCHAR)('0' + w->flags);
        all[n] = 0;
        wcscat(all + n, L"\t");
        wcscat(all + n, num);
        wcscat(all + n, L"\t");
        wcscat(all + n, w->word);
        wcscat(all + n, L"\t");
        wcscat(all + n, w->say);
        n += wcslen(all + n) + 1;
    }
    all[n++] = 0;
    if (d->n == 0)
        all[n++] = 0;
    rc = user_key(KEY_WRITE, &k);
    if (rc == ERROR_SUCCESS) {
        rc = RegSetValueExW(k, L"Dictionary", 0, REG_MULTI_SZ, (const BYTE *)all,
                            (DWORD)(n * sizeof(WCHAR)));
        RegCloseKey(k);
    }
    free(all);
    return changed(rc);
}

/* ---- the dictionary: using it -------------------------------------------- */

/* Part of a word, so that a word next to it is not one on its own. */
static int wordy(WCHAR c)
{
    return IsCharAlphaNumericW(c) || (c >= 0x300 && c < 0x370);
}

/* Chinese is written without spaces, so every character is next to another. */
static int unspaced(WCHAR c)
{
    return (c >= 0x2e80 && c < 0xa000) || (c >= 0xf900 && c < 0xfb00) || (c >= 0xd800 && c < 0xe000);
}

static int apostrophe(WCHAR c)
{
    return c == '\'' || c == 0x2019;
}

static int joins(WCHAR a, WCHAR b)
{
    return wordy(a) && wordy(b) && !unspaced(a) && !unspaced(b);
}

/*
 * Whether a word ends at `at`.  "don't" has no "don" in it and "dell'arte" no "dell",
 * but the word in "SQL's" is "SQL".
 */
static int ends(const WCHAR *t, ULONG n, ULONG at)
{
    WCHAR last = t[at - 1];

    if (at == n)
        return 1;
    if (joins(last, t[at]))
        return 0;
    if (!wordy(last) || unspaced(last) || !apostrophe(t[at]) || at + 1 >= n || !wordy(t[at + 1]))
        return 1;
    return (t[at + 1] == 's' || t[at + 1] == 'S') && (at + 2 >= n || !wordy(t[at + 2]));
}

/*
 * How much of the text at `at` is this word, or 0.  `t` is the text as it is and `f` in
 * small letters.  A space in the word is any amount of it in the text.
 */
static ULONG match(const TvWord *w, const WCHAR *t, const WCHAR *f, ULONG n, ULONG at)
{
    const WCHAR *in = (w->flags & TV_W_CASE) ? t : f;
    const WCHAR *want = (w->flags & TV_W_CASE) ? w->word : w->fold;
    ULONG i = at;
    int j;

    for (j = 0; j < w->len; j++) {
        if (want[j] == ' ') {
            if (i >= n || !spacey(in[i]))
                return 0;
            while (i < n && spacey(in[i]))
                i++;
        } else if (i < n && (in[i] == want[j] || (apostrophe(in[i]) && apostrophe(want[j])))) {
            i++;
        } else {
            return 0;
        }
    }
    return ends(t, n, i) ? i - at : 0;
}

/* The text being put together. */
typedef struct {
    WCHAR *p;
    size_t n, cap;
} Out;

static int out_add(Out *o, const WCHAR *s, size_t n)
{
    if (o->n + n + 1 > o->cap) {
        size_t cap = (o->n + n + 1) * 2;
        WCHAR *p = (WCHAR *)realloc(o->p, cap * sizeof *p);

        if (p == NULL)
            return 0;
        o->p = p;
        o->cap = cap;
    }
    memcpy(o->p + o->n, s, n * sizeof *s);
    o->n += n;
    o->p[o->n] = 0;
    return 1;
}

/*
 * The s of "tomato's" after a word in phonemes, which has to be one of them itself: on its
 * own after the word it would be read as the letter.  It is said as the engine says it,
 * by the sound before it, as in "cat's", "bus's" and "dog's".
 */
static const WCHAR *possessive(const WCHAR *said)
{
    size_t n = wcslen(said);

    while (n > 0 && ((said[n - 1] >= '0' && said[n - 1] <= '9') || said[n - 1] == ' '))
        n--;
    if (n > 0 && wcschr(L"PTKFXq", said[n - 1]) != NULL)
        return L"S";
    return n > 0 && wcschr(L"SZsz", said[n - 1]) != NULL ? L"|Z" : L"Z";
}

WCHAR *tv_dict_apply(const TvDict *d, const char *lang, const WCHAR *text, ULONG n,
                     ULONG *out_n, int *phonemes)
{
    Out o = { NULL, 0, 0 };
    WCHAR *fold = NULL;
    ULONG i, from = 0, len, best;
    const TvWord *hit;
    int j, ok = 1;

    if (d->n == 0 || n == 0)
        return NULL;
    fold = (WCHAR *)malloc((n + 1) * sizeof *fold);
    if (fold == NULL)
        return NULL;
    memcpy(fold, text, n * sizeof *fold);
    fold[n] = 0;
    CharLowerBuffW(fold, n);

    for (i = 0; ok && i < n; ) {
        hit = NULL;
        best = 0;
        for (j = 0; j < d->n; j++) {
            const TvWord *w = &d->w[j];
            int all = w->lang[0] == '*';

            if (w->fold[0] != fold[i] && !apostrophe(fold[i]))
                continue;
            if (i > 0 && joins(text[i - 1], text[i]))
                break;                  /* the middle of a word */
            if (!all && strcmp(w->lang, lang) != 0)
                continue;
            len = match(w, text, fold, n, i);
            /* the longest, and of two for the same word the one that says more about
             * where it is for */
            if (len > best || (len != 0 && len == best &&
                               ((hit->lang[0] == '*') - all > 0 ||
                                ((hit->lang[0] == '*') == all &&
                                 (w->flags & TV_W_CASE) > (hit->flags & TV_W_CASE))))) {
                best = len;
                hit = w;
            }
        }
        if (hit == NULL) {
            i++;
            continue;
        }
        ok = out_add(&o, text + from, i - from);
        if (ok && (hit->flags & TV_W_PHONEMES)) {
            const WCHAR *more = L"";

            if (i + best + 1 < n && apostrophe(text[i + best]) && wordy(text[i + best - 1])
                && wordy(text[i + best + 1])) {
                more = possessive(hit->say);        /* ends() has seen that it is an s */
                best += 2;
            }
            ok = out_add(&o, L"\x1b[1I", 4) && out_add(&o, hit->say, wcslen(hit->say))
                && out_add(&o, more, wcslen(more)) && out_add(&o, L"\x1b[0I", 4);
            *phonemes = 1;
        } else if (ok) {
            ok = out_add(&o, hit->say, wcslen(hit->say));
        }
        i += best;
        from = i;
    }
    if (ok && from > 0)
        ok = out_add(&o, text + from, n - from);
    free(fold);
    if (!ok || from == 0) {
        free(o.p);
        return NULL;
    }
    *out_n = (ULONG)o.n;
    return o.p;
}

/* ---- the languages that were installed ----------------------------------- */

int tv_languages_chosen(HKEY root, const WCHAR *key, WCHAR *list, DWORD cap)
{
    HKEY k;
    int ok;

    /* one value for both widths, from the 64-bit view */
    if (RegOpenKeyExW(root, key, 0, KEY_READ | KEY_WOW64_64KEY, &k) != ERROR_SUCCESS)
        return 0;
    ok = get_string(k, L"Languages", list, (int)cap);
    RegCloseKey(k);
    return ok;
}

/* MATCHED WHOLE, for the reason voice_langid in tvsapi.c is: "en" must not take British
 * English in with it. */
int tv_language_listed(const WCHAR *list, const char *code)
{
    while (*list) {
        const char *c = code;

        while (*list == L' ')
            list++;
        while (*c != '\0' && (WCHAR)(unsigned char)*c == *list) {
            c++;
            list++;
        }
        if (*c == '\0' && (*list == L' ' || *list == L'\0'))
            return 1;
        while (*list && *list != L' ')
            list++;
    }
    return 0;
}
