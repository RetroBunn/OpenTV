/*
 * One voice in a file: see voicefile.h.
 *
 * It is JSON in UTF-8:
 *
 *   { "format": "opentv-voice", "version": 1, "name": "...", "base": "en:0",
 *     "settings": { "pitch": 100, ... } }
 *
 * and may have come from anybody, so whatever else is in it is passed over, a number out
 * of its range is taken to the end of it, and what is not such a file is refused in the
 * same words as the add-on has.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "voicefile.h"

#define FILE_MOST  (64 * 1024)      /* more than a voice needs */
#define DEEPEST    64

/* ---- reading JSON -------------------------------------------------------- */

typedef struct {
    const unsigned char *p, *end;
    int bad;
} Json;

static int peek(Json *j)
{
    while (j->p < j->end && (*j->p == ' ' || *j->p == '\t' || *j->p == '\n' || *j->p == '\r'))
        j->p++;
    return j->p < j->end ? *j->p : -1;
}

static int eat(Json *j, int c)
{
    if (j->bad || peek(j) != c)
        return 0;
    j->p++;
    return 1;
}

static void want(Json *j, int c)
{
    if (!eat(j, c))
        j->bad = 1;
}

static unsigned hex4(Json *j)
{
    unsigned v = 0;
    int i;

    for (i = 0; i < 4; i++) {
        int c = j->p < j->end ? *j->p++ : 0;

        v <<= 4;
        if (c >= '0' && c <= '9')
            v += (unsigned)(c - '0');
        else if ((c | 32) >= 'a' && (c | 32) <= 'f')
            v += (unsigned)((c | 32) - 'a' + 10);
        else
            j->bad = 1;
    }
    return v;
}

/* A string, as much of it as there is room for. */
static void text(Json *j, WCHAR *out, int cap)
{
    int n = 0;

    out[0] = 0;
    want(j, '"');
    while (!j->bad) {
        unsigned c, more, i;

        if (j->p >= j->end || *j->p < 0x20) {
            j->bad = 1;
            break;
        }
        c = *j->p++;
        if (c == '"')
            break;
        if (c == '\\') {
            c = j->p < j->end ? *j->p++ : 0;
            switch (c) {
            case '"': case '\\': case '/': break;
            case 'b': c = 8; break;
            case 'f': c = 12; break;
            case 'n': c = 10; break;
            case 'r': c = 13; break;
            case 't': c = 9; break;
            case 'u': c = hex4(j); break;
            default: j->bad = 1;
            }
        } else if (c >= 0x80) {
            more = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : 1;
            if (c < 0xc2 || c > 0xf4 || (size_t)(j->end - j->p) < more) {
                j->bad = 1;
                break;
            }
            c &= 0x3fu >> more;
            for (i = 0; i < more; i++) {
                if ((*j->p & 0xc0) != 0x80)
                    j->bad = 1;
                c = c << 6 | (*j->p++ & 0x3f);
            }
        }
        if (c >= 0x10000) {
            if (n + 2 < cap) {
                out[n++] = (WCHAR)(0xd800 + ((c - 0x10000) >> 10));
                out[n++] = (WCHAR)(0xdc00 + ((c - 0x10000) & 0x3ff));
            }
        } else if (n + 1 < cap) {
            out[n++] = (WCHAR)c;
        }
    }
    out[n] = 0;
}

static int number_next(Json *j)
{
    int c = peek(j);

    return c == '-' || (c >= '0' && c <= '9');
}

/* The number that is next.  0 is answered for one that is not whole. */
static int whole(Json *j, int32_t *out)
{
    int64_t v = 0;
    int minus, digits = 0, is = 1;

    peek(j);
    minus = j->p < j->end && *j->p == '-';
    j->p += minus;
    for (; j->p < j->end && *j->p >= '0' && *j->p <= '9'; j->p++, digits++)
        if (v < 100000000)
            v = v * 10 + (*j->p - '0');
    if (digits == 0)
        j->bad = 1;
    while (j->p < j->end && (strchr("+-.eE", *j->p) != NULL || (*j->p >= '0' && *j->p <= '9'))
           && *j->p != 0) {
        j->p++;
        is = 0;
    }
    *out = (int32_t)(minus ? -v : v);
    return is && !j->bad;
}

static void skip(Json *j, int deep);

/* The members of an object, or what is in an array, that nobody has asked for. */
static void skip_all(Json *j, int close, int deep)
{
    WCHAR key[2];

    j->p++;
    if (eat(j, close))
        return;
    do {
        if (close == '}') {
            text(j, key, 2);
            want(j, ':');
        }
        skip(j, deep + 1);
    } while (eat(j, ','));
    want(j, close);
}

static void skip(Json *j, int deep)
{
    static const char *const words[3] = { "true", "false", "null" };
    WCHAR s[2];
    int32_t n;
    int c = peek(j), i;

    if (deep > DEEPEST)
        j->bad = 1;
    if (j->bad)
        return;
    if (c == '{' || c == '[') {
        skip_all(j, c == '{' ? '}' : ']', deep);
    } else if (c == '"') {
        text(j, s, 2);
    } else if (number_next(j)) {
        whole(j, &n);
    } else {
        for (i = 0; i < 3; i++) {
            size_t len = strlen(words[i]);

            if ((size_t)(j->end - j->p) >= len && memcmp(j->p, words[i], len) == 0) {
                j->p += len;
                return;
            }
        }
        j->bad = 1;
    }
}

/* ---- a voice ------------------------------------------------------------- */

static int is_ascii(const WCHAR *w, const char *s)
{
    while (*s && *w == (WCHAR)(unsigned char)*s) {
        w++;
        s++;
    }
    return *w == 0 && *s == 0;
}

static int refuse(WCHAR *why, const WCHAR *name, const WCHAR *said)
{
    why[0] = 0;
    if (name != NULL)
        wcscpy(why, name);
    wcscat(why, said);
    return 0;
}

static int parse(const unsigned char *data, size_t size, TvCustom *v, WCHAR *why)
{
    static const WCHAR not_one[] = L"This is not an OpenTV voice.";
    Json j = { data, data + size, 0 };
    WCHAR key[40], format[40] = L"", base[24] = L"", name[2048] = L"";
    char code[24];
    int32_t version = 0, values[TV_VALUES_MAX];
    int count = tvtts_voice_param_count(), settings = 0, named = 0, i, wrong = -1;
    char has[TV_VALUES_MAX];

    memset(has, 0, sizeof has);
    if (size >= 3 && memcmp(data, "\xef\xbb\xbf", 3) == 0)
        j.p += 3;
    if (peek(&j) != '{')
        return refuse(why, NULL, not_one);
    j.p++;
    if (!eat(&j, '}')) {
        do {
            text(&j, key, 40);
            want(&j, ':');
            if (is_ascii(key, "format") && peek(&j) == '"') {
                text(&j, format, 40);
            } else if (is_ascii(key, "version") && number_next(&j)) {
                if (!whole(&j, &version))
                    version = 0;
            } else if (is_ascii(key, "name") && peek(&j) == '"') {
                text(&j, name, 2048);
                named = 1;
            } else if (is_ascii(key, "base") && peek(&j) == '"') {
                text(&j, base, 24);
            } else if (is_ascii(key, "settings") && peek(&j) == '{') {
                settings = 1;
                wrong = -1;
                memset(has, 0, sizeof has);
                j.p++;
                if (eat(&j, '}'))
                    continue;
                do {
                    text(&j, key, 40);
                    want(&j, ':');
                    for (i = 0; i < count; i++)
                        if (is_ascii(key, tvtts_voice_param(i)->key))
                            break;
                    if (i == count || i >= TV_VALUES_MAX) {
                        skip(&j, 2);
                    } else if (!number_next(&j)) {
                        skip(&j, 2);
                        wrong = i;
                    } else if (!whole(&j, &values[i])) {
                        wrong = i;
                    } else {
                        has[i] = 1;
                    }
                } while (eat(&j, ','));
                want(&j, '}');
            } else {
                skip(&j, 1);
            }
        } while (eat(&j, ','));
        want(&j, '}');
    }
    if (j.bad || peek(&j) != -1 || !is_ascii(format, "opentv-voice"))
        return refuse(why, NULL, not_one);
    if (version != 1)
        return refuse(why, NULL, L"This voice was made with a newer version of OpenTV.");
    if (!named)
        return refuse(why, NULL, L"The voice has no name.");
    memset(v, 0, sizeof *v);
    if (!tv_clean_name(name, v->name))
        return refuse(why, NULL, L"The voice needs a name.");
    for (i = 0; base[i] && base[i] < 0x7f; i++)
        code[i] = (char)base[i];
    code[i] = 0;
    v->like = base[i] ? -1 : tv_voice_of_base(code);
    if (v->like < 0)
        return refuse(why, v->name,
                      L" is made from a voice that this version of OpenTV does not have.");
    if (!settings)
        return refuse(why, v->name, L" has no settings.");
    if (wrong >= 0) {
        size_t n;

        refuse(why, v->name, L" has something other than a number for ");
        n = wcslen(why);
        MultiByteToWideChar(CP_UTF8, 0, tvtts_voice_param(wrong)->name, -1, why + n, 60);
        CharLowerW(why + n);
        wcscat(why, L".");
        return 0;
    }
    tv_voice_defaults(v->like, v->values);
    for (i = 0; i < count && i < TV_VALUES_MAX; i++) {
        const tvtts_voice_param_info *p = tvtts_voice_param(i);

        if (has[i])
            v->values[i] = values[i] < p->min ? p->min : values[i] > p->max ? p->max : values[i];
    }
    return 1;
}

int tv_file_read(const WCHAR *path, TvCustom *v, WCHAR *why)
{
    unsigned char *data = (unsigned char *)malloc(FILE_MOST + 1);
    DWORD size = 0, error = 0;
    HANDLE f;
    int ok = 0;

    if (data == NULL)
        return refuse(why, NULL, L"There is not enough memory.");
    f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE || !ReadFile(f, data, FILE_MOST + 1, &size, NULL))
        error = GetLastError();
    if (f != INVALID_HANDLE_VALUE)
        CloseHandle(f);
    if (error != 0) {
        refuse(why, NULL, L"The file could not be read.  ");
        FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, error, 0,
                       why + wcslen(why), TV_WHY - 40, NULL);
    } else if (size > FILE_MOST) {
        refuse(why, NULL, L"This is not an OpenTV voice.");
    } else {
        ok = parse(data, size, v, why);
    }
    free(data);
    return ok;
}

/* ---- writing ------------------------------------------------------------- */

typedef struct {
    char  *p;
    size_t n;
} Bytes;

static void add(Bytes *b, const char *s)
{
    size_t n = strlen(s);

    memcpy(b->p + b->n, s, n);
    b->n += n;
}

static void add_number(Bytes *b, int32_t v)
{
    char tmp[16];
    int n = 15, minus = v < 0;
    uint32_t u = minus ? 0u - (uint32_t)v : (uint32_t)v;

    tmp[n] = 0;
    do {
        tmp[--n] = (char)('0' + u % 10);
        u /= 10;
    } while (u > 0);
    if (minus)
        tmp[--n] = '-';
    add(b, tmp + n);
}

/* Byte for byte what the add-on writes for the same voice. */
DWORD tv_file_write(const WCHAR *path, const TvCustom *v)
{
    char name[TV_NAME_MAX * 3 + 1], base[24];
    int count = tvtts_voice_param_count(), i;
    Bytes b = { NULL, 0 };
    DWORD wrote = 0, error = 0;
    HANDLE f;

    b.p = (char *)malloc(2048 + (size_t)count * 80);
    if (b.p == NULL)
        return ERROR_NOT_ENOUGH_MEMORY;
    WideCharToMultiByte(CP_UTF8, 0, v->name, -1, name, sizeof name, NULL, NULL);
    tv_base_of(v->like, base, sizeof base);
    add(&b, "{\r\n\t\"format\": \"opentv-voice\",\r\n\t\"version\": 1,\r\n\t\"name\": \"");
    for (i = 0; name[i]; i++) {
        if (name[i] == '"' || name[i] == '\\')
            b.p[b.n++] = '\\';
        b.p[b.n++] = name[i];
    }
    add(&b, "\",\r\n\t\"base\": \"");
    add(&b, base);
    add(&b, "\",\r\n\t\"settings\": {");
    for (i = 0; i < count && i < TV_VALUES_MAX; i++) {
        add(&b, i ? ",\r\n\t\t\"" : "\r\n\t\t\"");
        add(&b, tvtts_voice_param(i)->key);
        add(&b, "\": ");
        add_number(&b, v->values[i]);
    }
    add(&b, "\r\n\t}\r\n}");
    f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE || !WriteFile(f, b.p, (DWORD)b.n, &wrote, NULL))
        error = GetLastError();
    else if (wrote != b.n)
        error = ERROR_DISK_FULL;
    if (f != INVALID_HANDLE_VALUE)
        CloseHandle(f);
    free(b.p);
    return error;
}
