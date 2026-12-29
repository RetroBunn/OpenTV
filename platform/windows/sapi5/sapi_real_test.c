/*
 * The server as a program has it, through SAPI itself.
 *
 * sapi_test.c calls the server directly, with a token and a site of its own, and so
 * cannot say whether SAPI finds the voices or what it does with them.  This asks for
 * them the way any program does, and speaks into memory.
 *
 * It changes nothing on the computer.  Windows lets a process have a registry file of
 * its own and put it where HKEY_LOCAL_MACHINE and HKEY_CURRENT_USER are, for itself
 * alone, so the server is registered into that, the settings are kept in it, and SAPI
 * reads its voices from it.  If that cannot be done the test stops before it writes
 * anything.  The classes are given to COM by hand, since COM does not look there.
 *
 *   build\check\sapi_real_test.exe build\bin\tvsapi64.dll
 */
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#define INITGUID
#include <windows.h>
#include <initguid.h>
#include <process.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sapi_ddk.h"
#include "settings.h"

DEFINE_GUID(CLSID_OpenTVEngine,
            0xc9b0b616, 0x4c0f, 0x45ac, 0xb4,0x35, 0xde,0x58,0x66,0xe7,0x5b,0x2e);
DEFINE_GUID(CLSID_OpenTVVoices,
            0x5a791d58, 0x4970, 0x4d8c, 0x88,0xab, 0x33,0x07,0xa1,0xe9,0xb9,0x30);

static int g_fail, g_ran;

static void ok(int yes, const char *what)
{
    g_ran++;
    if (!yes)
        g_fail++;
    printf("%s %s\n", yes ? "ok  " : "FAIL", what);
    fflush(stdout);
}

/* ---- a registry of our own ----------------------------------------------- */

static int copy_key(HKEY from, HKEY to, const WCHAR *but)
{
    static BYTE data[65536];
    WCHAR name[256];
    DWORD i, n, size, type;
    HKEY a, b;
    int fine = 1;

    for (i = 0; ; i++) {
        n = 256;
        size = sizeof data;
        if (RegEnumValueW(from, i, name, &n, NULL, &type, data, &size) != ERROR_SUCCESS)
            break;
        RegSetValueExW(to, name, 0, type, data, size);
    }
    for (i = 0; fine; i++) {
        n = 256;
        if (RegEnumKeyExW(from, i, name, &n, NULL, NULL, NULL, NULL) != ERROR_SUCCESS)
            break;
        if (but != NULL && lstrcmpiW(name, but) == 0)
            continue;
        if (RegOpenKeyExW(from, name, 0, KEY_READ, &a) != ERROR_SUCCESS)
            continue;
        fine = RegCreateKeyExW(to, name, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &b, NULL) == ERROR_SUCCESS
            && copy_key(a, b, NULL);
        RegCloseKey(a);
        RegCloseKey(b);
    }
    return fine;
}

static int own_registry(const WCHAR *file)
{
    static const WCHAR speech[] = L"SOFTWARE\\Microsoft\\Speech";
    HKEY all, machine, user, from, to;

    DeleteFileW(file);
    if (RegLoadAppKeyW(file, &all, KEY_ALL_ACCESS, 0, 0) != ERROR_SUCCESS)
        return 0;
    if (RegCreateKeyExW(all, L"Machine", 0, NULL, 0, KEY_ALL_ACCESS, NULL, &machine, NULL)
        || RegCreateKeyExW(all, L"User", 0, NULL, 0, KEY_ALL_ACCESS, NULL, &user, NULL))
        return 0;
    /* SAPI's own settings, which it does not speak without, and none of the voices */
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, speech, 0, KEY_READ, &from)
        || RegCreateKeyExW(machine, speech, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &to, NULL))
        return 0;
    if (!copy_key(from, to, L"Voices"))
        return 0;
    RegCloseKey(from);
    RegCloseKey(to);
    if (RegCreateKeyExW(user, L"SOFTWARE\\Microsoft\\Speech\\Voices", 0, NULL, 0, KEY_ALL_ACCESS,
                        NULL, &to, NULL))
        return 0;
    RegCloseKey(to);
    return RegOverridePredefKey(HKEY_LOCAL_MACHINE, machine) == ERROR_SUCCESS
        && RegOverridePredefKey(HKEY_CURRENT_USER, user) == ERROR_SUCCESS;
}

/* ---- SAPI, as sphelper.h has it for C++ ---------------------------------- */

static IEnumSpObjectTokens *voices(const WCHAR *with)
{
    ISpObjectTokenCategory *cat = NULL;
    IEnumSpObjectTokens *list = NULL;

    if (FAILED(CoCreateInstance(&CLSID_SpObjectTokenCategory, NULL, CLSCTX_ALL,
                                &IID_ISpObjectTokenCategory, (void **)&cat)))
        return NULL;
    if (SUCCEEDED(ISpObjectTokenCategory_SetId(cat, SPCAT_VOICES, FALSE)))
        ISpObjectTokenCategory_EnumTokens(cat, with, NULL, &list);
    ISpObjectTokenCategory_Release(cat);
    return list;
}

static ULONG count(const WCHAR *with)
{
    IEnumSpObjectTokens *list = voices(with);
    ULONG n = 0;

    if (list != NULL) {
        IEnumSpObjectTokens_GetCount(list, &n);
        IEnumSpObjectTokens_Release(list);
    }
    return n;
}

static int text_is(ISpObjectToken *t, const WCHAR *key, const WCHAR *value, const WCHAR *want)
{
    ISpDataKey *in = NULL;
    WCHAR *got = NULL;
    int yes = 0;

    if (key == NULL)
        ISpObjectToken_GetStringValue(t, value, &got);
    else if (SUCCEEDED(ISpObjectToken_OpenKey(t, key, &in)))
        ISpDataKey_GetStringValue(in, value, &got);
    if (got != NULL)
        yes = wcscmp(got, want) == 0;
    if (!yes)
        printf("     has \"%ls\" and not \"%ls\"\n", got ? got : L"(nothing)", want);
    CoTaskMemFree(got);
    if (in != NULL)
        ISpDataKey_Release(in);
    return yes;
}

/* The voice that is listed under a name, or NULL. */
static ISpObjectToken *voice_named(const WCHAR *name)
{
    IEnumSpObjectTokens *list = voices(NULL);
    ISpObjectToken *t = NULL;
    WCHAR *got;
    int yes = 0;

    while (list != NULL && !yes && IEnumSpObjectTokens_Next(list, 1, &t, NULL) == S_OK) {
        got = NULL;
        ISpObjectToken_GetStringValue(t, NULL, &got);
        yes = got != NULL && wcscmp(got, name) == 0;
        CoTaskMemFree(got);
        if (!yes)
            ISpObjectToken_Release(t);
    }
    if (list != NULL)
        IEnumSpObjectTokens_Release(list);
    return yes ? t : NULL;
}

typedef struct {
    ISpVoice *voice;
    ISpStream *stream;
    IStream *memory;
    uint32_t hz;
} Speaker;

static WAVEFORMATEX wave(uint32_t hz)
{
    WAVEFORMATEX f;

    memset(&f, 0, sizeof f);
    f.wFormatTag = WAVE_FORMAT_PCM;
    f.nChannels = 1;
    f.nSamplesPerSec = hz;
    f.wBitsPerSample = 16;
    f.nBlockAlign = 2;
    f.nAvgBytesPerSec = hz * 2;
    return f;
}

/* Speak into memory from here on, in a format. */
static int listen_at(Speaker *s, uint32_t hz)
{
    WAVEFORMATEX f = wave(hz);
    HRESULT hr;

    if (s->stream != NULL)
        ISpStream_Release(s->stream);
    if (s->memory != NULL)
        IStream_Release(s->memory);
    s->stream = NULL;
    s->memory = NULL;
    s->hz = hz;
    hr = CreateStreamOnHGlobal(NULL, TRUE, &s->memory);
    if (SUCCEEDED(hr))
        hr = CoCreateInstance(&CLSID_SpStream, NULL, CLSCTX_ALL, &IID_ISpStream, (void **)&s->stream);
    if (SUCCEEDED(hr))
        hr = ISpStream_SetBaseStream(s->stream, s->memory, &SPDFID_WaveFormatEx, &f);
    if (SUCCEEDED(hr))
        hr = ISpVoice_SetOutput(s->voice, (IUnknown *)s->stream, TRUE);
    return SUCCEEDED(hr);
}

static int speaker(Speaker *s, uint32_t hz)
{
    memset(s, 0, sizeof *s);
    return SUCCEEDED(CoCreateInstance(&CLSID_SpVoice, NULL, CLSCTX_ALL, &IID_ISpVoice,
                                      (void **)&s->voice)) && listen_at(s, hz);
}

static void speaker_done(Speaker *s)
{
    if (s->voice != NULL)
        ISpVoice_Release(s->voice);
    if (s->stream != NULL)
        ISpStream_Release(s->stream);
    if (s->memory != NULL)
        IStream_Release(s->memory);
}

/* What is said, as samples to free(); *n is how many, 0 if it could not be. */
static short *said(Speaker *s, const WCHAR *text, ULONG *n)
{
    LARGE_INTEGER zero;
    ULARGE_INTEGER size;
    HGLOBAL h;
    short *out = NULL;
    HRESULT hr;

    *n = 0;
    if (!listen_at(s, s->hz))
        return NULL;
    hr = ISpVoice_Speak(s->voice, text, SPF_IS_NOT_XML, NULL);
    if (FAILED(hr)) {
        printf("     Speak: %08lx\n", (unsigned long)hr);
        return NULL;
    }
    zero.QuadPart = 0;
    if (FAILED(IStream_Seek(s->memory, zero, STREAM_SEEK_END, &size))
        || FAILED(GetHGlobalFromStream(s->memory, &h)))
        return NULL;
    out = (short *)malloc((size_t)size.QuadPart + 2);
    if (out != NULL) {
        memcpy(out, GlobalLock(h), (size_t)size.QuadPart);
        GlobalUnlock(h);
        *n = (ULONG)(size.QuadPart / 2);
    }
    return out;
}

/* ---- the library itself, to compare with --------------------------------- */

typedef struct {
    short *p;
    ULONG n, cap;
} Pcm;

static int TVTTS_CALL on_audio(const tvtts_event *ev, void *user)
{
    Pcm *b = (Pcm *)user;

    if (ev->type != TVTTS_AUDIO)
        return 0;
    if (b->n + ev->count > b->cap) {
        b->cap = (b->n + ev->count) * 2;
        b->p = (short *)realloc(b->p, b->cap * sizeof *b->p);
    }
    memcpy(b->p + b->n, ev->samples, ev->count * sizeof *b->p);
    b->n += ev->count;
    return 0;
}

static Pcm direct(uint32_t hz, int voice, const WCHAR *text)
{
    tvtts_synth *s = tvtts_create(hz);
    Pcm b = { NULL, 0, 0 };

    tvtts_set_voice(s, voice);
    tvtts_set_pitch(s, tvtts_voice_pitch(voice));
    tvtts_set_rate(s, tvtts_voice_rate(voice));
    tvtts_speak_utf16(s, (const uint16_t *)text, on_audio, &b);
    tvtts_destroy(s);
    return b;
}

/* SAPI may put silence after what a voice says, and nothing else. */
static int same(const short *a, ULONG na, Pcm b)
{
    ULONG i;
    int yes = a != NULL && b.n > 1000 && na >= b.n
        && memcmp(a, b.p, b.n * sizeof *a) == 0;

    for (i = b.n; yes && i < na; i++)
        yes = a[i] == 0;
    if (!yes)
        printf("     %lu samples and %lu\n", (unsigned long)na, (unsigned long)b.n);
    return yes;
}

/* Say something through SAPI and with the library, and compare. */
static int matches(Speaker *s, const WCHAR *text, int voice, const WCHAR *as)
{
    ULONG n;
    short *a = said(s, text, &n);
    Pcm b = direct(s->hz, voice, as);
    int yes = same(a, n, b);

    free(a);
    free(b.p);
    return yes;
}

/*
 * Stop a voice that is saying nothing but phonemes, at many different times, and have it
 * say something ordinary each time.
 */
static int stopped_in_phonemes(Speaker *s, int voice)
{
    static WCHAR text[7 * 3000 + 1];
    LARGE_INTEGER zero;
    ULARGE_INTEGER size;
    int i, good = 0, cut = 0;

    for (i = 0; i < 3000; i++)
        wcscpy(text + 7 * i, L"tomato ");
    for (i = 0; i < 25; i++) {
        if (!listen_at(s, s->hz)
            || FAILED(ISpVoice_Speak(s->voice, text, SPF_ASYNC | SPF_IS_NOT_XML, NULL)))
            return 0;
        Sleep(1 + i % 9);
        ISpVoice_Speak(s->voice, NULL, SPF_PURGEBEFORESPEAK, NULL);
        /* it had begun, and was nowhere near the end */
        zero.QuadPart = 0;
        cut += SUCCEEDED(IStream_Seek(s->memory, zero, STREAM_SEEK_END, &size))
            && size.QuadPart > 0 && size.QuadPart < 3000 * 2000;
        good += matches(s, L"The zorblat, my friend.", voice, L"The banana, my friend.");
    }
    printf("     %d of %d right, %d of them stopped in the middle\n", good, i, cut);
    return cut > i / 2 && good == i;
}

/* ---- which words the dictionary takes ------------------------------------ */

static void test_words(void)
{
    static const struct { const char *lang; unsigned flags; const WCHAR *word, *say; } W[] = {
        { "*",  0, L"SQL", L"sequel" },
        { "*",  0, L"don", L"DON" },
        { "*",  TV_W_CASE, L"US", L"you ess" },
        { "en", 0, L"new york", L"NY" },
        { "en", 0, L"new york city", L"NYC" },
        { "*",  0, L"tomato", L"any" },
        { "en", TV_W_PHONEMES, L"tomato", L"T|MA1tO" },
        { "en", TV_W_PHONEMES, L"cat", L"Ka1T" },
        { "en", TV_W_PHONEMES, L"bus", L"Bv1S" },
        { "*",  0, L"C++", L"see plus plus" },
        { "*",  0, L"\x00c9tude", L"study" },
        { "*",  0, L"can't", L"cannot" },
        { "zh", 0, L"\x4f60\x597d", L"hello" },
        { "fr", 0, L"eau", L"water" },
        { "it", 0, L"dell", L"computer" },
    };
    static const struct { const char *lang; const WCHAR *text, *want; } T[] = {
        { "en", L"SQL", L"sequel" },
        { "en", L"sql, Sql and SQL.", L"sequel, sequel and sequel." },
        { "en", L"MySQL, SQLite, SQL2, 2SQL", NULL },
        { "en", L"my_sql_table", L"my_sequel_table" },
        { "en", L"SQL's and SQL\x2019s and (SQL)", L"sequel's and sequel\x2019s and (sequel)" },
        { "en", L"don't", NULL },
        { "en", L"Don does", L"DON does" },
        { "en", L"US and us and Us", L"you ess and us and Us" },
        { "en", L"New York City and New  York\nand new\x00a0york", L"NYC and NY\nand NY" },
        { "de", L"New York", NULL },
        { "de", L"tomato", L"any" },
        { "en", L"tomato", L"\x1b[1IT|MA1tO\x1b[0I" },
        { "en", L"The tomato's red", L"The \x1b[1IT|MA1tOZ\x1b[0I red" },
        { "en", L"cat's bus\x2019s", L"\x1b[1IKa1TS\x1b[0I \x1b[1IBv1S|Z\x1b[0I" },
        { "en", L"cat'", L"\x1b[1IKa1T\x1b[0I'" },
        { "en", L"C++ is, C++", L"see plus plus is, see plus plus" },
        { "en", L"\x00e9TUDE \x00c9tudes", L"study \x00c9tudes" },
        { "en", L"can't can\x2019t", L"cannot cannot" },
        { "zh", L"\x6211\x8bf4\x4f60\x597d\x5417", L"\x6211\x8bf4hello\x5417" },
        { "fr", L"l'eau, l\x2019" L"eau, beau", L"l'water, l\x2019water, beau" },
        { "it", L"dell'arte dell", L"dell'arte computer" },
        { "en", L"", NULL },
        { "en", L"nothing here", NULL },
    };
    TvDict d;
    int i, phonemes, fine;
    ULONG n;
    char what[80];

    memset(&d, 0, sizeof d);
    for (i = 0; i < (int)(sizeof W / sizeof *W); i++)
        tv_dict_put(&d, -1, W[i].lang, W[i].flags, W[i].word, W[i].say);
    ok(d.n == (int)(sizeof W / sizeof *W), "a dictionary of difficult words");
    ok(tv_dict_put(&d, -1, "en", TV_W_PHONEMES, L"x", L"H[H") < 0
       && tv_dict_put(&d, -1, "en", TV_W_PHONEMES, L"x", L"aT)") < 0
       && tv_dict_put(&d, -1, "en", TV_W_PHONEMES, L"x", L"T\x00e9") < 0
       && tv_dict_put(&d, -1, "de", TV_W_PHONEMES, L"x", L"Ka1T") < 0
       && tv_dict_put(&d, -1, "*", TV_W_PHONEMES, L"x", L"Ka1T") < 0
       && d.n == (int)(sizeof W / sizeof *W),
       "phonemes that are not, or not for English, are refused");
    for (i = 0; i < (int)(sizeof T / sizeof *T); i++) {
        WCHAR *got;

        n = 0;
        phonemes = 0;
        got = tv_dict_apply(&d, T[i].lang, T[i].text, (ULONG)wcslen(T[i].text), &n, &phonemes);
        fine = got == NULL ? T[i].want == NULL
                           : T[i].want != NULL && n == wcslen(T[i].want) && wcscmp(got, T[i].want) == 0
                             && phonemes == (wcschr(got, 0x1b) != NULL);
        sprintf(what, "text %d is changed where it should be, and nowhere else", i + 1);
        ok(fine, what);
        if (!fine)
            for (n = 0; got != NULL && got[n]; n++)
                printf(got[n] < 0x7f && got[n] >= 0x20 ? "%c" : "<%x>", got[n]);
        free(got);
    }
    tv_dict_free(&d);
}

/* ---- voices speaking at once --------------------------------------------- */

#define AT_ONCE 7

typedef struct {
    WCHAR name[128];
    WCHAR text[128];
    Pcm want;
    int good, rounds;
} Job;

static unsigned __stdcall speak_job(void *arg)
{
    Job *j = (Job *)arg;
    ISpObjectToken *t;
    Speaker s;
    ULONG n;
    short *a;
    int i;

    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    t = voice_named(j->name);
    if (t != NULL && speaker(&s, 11025) && SUCCEEDED(ISpVoice_SetVoice(s.voice, t))) {
        for (i = 0; i < j->rounds; i++) {
            a = said(&s, j->text, &n);
            j->good += same(a, n, j->want);
            free(a);
        }
        speaker_done(&s);
    }
    if (t != NULL)
        ISpObjectToken_Release(t);
    CoUninitialize();
    return 0;
}

/* -------------------------------------------------------------------------- */

typedef HRESULT (__stdcall *GetClassObjectFn)(REFCLSID, REFIID, void **);

static int param(const char *key)
{
    int i;

    for (i = 0; i < tvtts_voice_param_count(); i++)
        if (strcmp(tvtts_voice_param(i)->key, key) == 0)
            return i;
    return 0;
}

static TvCustom make(const WCHAR *name, const char *base, const char *key, int32_t value)
{
    TvCustom v;

    memset(&v, 0, sizeof v);
    wcscpy(v.name, name);
    v.like = tv_voice_of_base(base);
    tv_voice_defaults(v.like, v.values);
    v.values[param(key)] = value;
    return v;
}

int main(int argc, char **argv)
{
    static const GUID *const classes[2] = { &CLSID_OpenTVEngine, &CLSID_OpenTVVoices };
    const char *dll = argc > 1 ? argv[1] : "build/bin/tvsapi64.dll";
    WCHAR hive[MAX_PATH];
    HMODULE mod;
    GetClassObjectFn dgco;
    HRESULT (__stdcall *reg)(void);
    HRESULT (__stdcall *unreg)(void);
    ISpObjectToken *t, *again;
    ULONG base, n, m;
    Speaker s;
    TvCustom deep, high, v;
    TvDict d;
    WCHAR *id;
    short *a;
    DWORD cookie;
    int i, slot, numbers[8];

    if (!GetFullPathNameW(sizeof(void *) == 8 ? L"build\\check\\sapi_real64.hive"
                                              : L"build\\check\\sapi_real32.hive",
                          MAX_PATH, hive, NULL) || !own_registry(hive)) {
        printf("no registry of our own to be had, so nothing was tried\n");
        return 2;
    }
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    mod = LoadLibraryA(dll);
    if (mod == NULL) {
        printf("cannot load %s (%lu)\n", dll, GetLastError());
        return 2;
    }
    dgco = (GetClassObjectFn)(void *)GetProcAddress(mod, "DllGetClassObject");
    reg = (HRESULT (__stdcall *)(void))(void *)GetProcAddress(mod, "DllRegisterServer");
    unreg = (HRESULT (__stdcall *)(void))(void *)GetProcAddress(mod, "DllUnregisterServer");
    for (i = 0; i < 2; i++) {
        IUnknown *factory = NULL;

        dgco(classes[i], &IID_IUnknown, (void **)&factory);
        ok(factory != NULL && SUCCEEDED(CoRegisterClassObject(classes[i], factory,
               CLSCTX_INPROC_SERVER, REGCLS_MULTIPLEUSE, &cookie)),
           i == 0 ? "the engine's class is there" : "and the class for custom voices");
    }

    test_words();

    /* --- the voices of the library --- */
    ok(count(NULL) == 0, "there are no voices to begin with");
    ok(SUCCEEDED(reg()), "registering succeeds");
    base = count(NULL);
    ok(base == (ULONG)tvtts_voice_count(), "SAPI lists every voice of the library");

    t = voice_named(L"OpenTV Peter (American English)");
    ok(t != NULL, "Peter is among them");
    ok(speaker(&s, 11025), "SAPI speaks into memory");
    ok(SUCCEEDED(ISpVoice_SetVoice(s.voice, t)), "it takes Peter");
    ISpObjectToken_Release(t);
    ok(matches(&s, L"Hello there, my friend.", 0, L"Hello there, my friend."),
       "what it gets is what the library says, sample for sample");

    /* --- the sample rate --- */
    ok(tv_settings_rate() == TV_RATE_DEFAULT, "the rate is 11 kHz until another is chosen");
    for (i = 0; i < TV_RATES; i++) {
        char what[80];

        tv_settings_put_rate(i);
        s.hz = tvtts_sample_rate_hz(i);
        sprintf(what, "the same voice goes on at %lu Hz", (unsigned long)s.hz);
        ok(tv_settings_rate() == i && matches(&s, L"Hello there, my friend.", 0,
                                              L"Hello there, my friend."), what);
    }
    /* a program that changes nothing of its own between two things it says */
    {
        LARGE_INTEGER zero;
        ULARGE_INTEGER first, second;
        HGLOBAL h;
        Pcm c;

        zero.QuadPart = 0;
        tv_settings_put_rate(1);
        listen_at(&s, 48000);
        ISpVoice_Speak(s.voice, L"One.", SPF_IS_NOT_XML, NULL);
        IStream_Seek(s.memory, zero, STREAM_SEEK_END, &first);
        tv_settings_put_rate(6);
        ISpVoice_Speak(s.voice, L"One.", SPF_IS_NOT_XML, NULL);
        IStream_Seek(s.memory, zero, STREAM_SEEK_END, &second);
        c = direct(48000, 0, L"One.");
        GetHGlobalFromStream(s.memory, &h);
        ok(same((short *)GlobalLock(h) + first.QuadPart / 2,
                (ULONG)((second.QuadPart - first.QuadPart) / 2), c),
           "a new rate is in the next thing a program says");
        GlobalUnlock(h);
        free(c.p);
    }
    /* what a program that wants another rate gets has to last as long */
    tv_settings_put_rate(6);
    s.hz = 22050;
    a = said(&s, L"Hello there, my friend.", &n);
    free(a);
    tv_settings_put_rate(0);
    a = said(&s, L"Hello there, my friend.", &m);
    free(a);
    ok(n > 20000 && labs((long)n - (long)m) < 1500,
       "a program that asks for a rate of its own hears the same length at any other");
    tv_settings_put_rate(TV_RATE_DEFAULT);
    s.hz = 11025;

    /* --- voices of a person's own --- */
    deep = make(L"Deep Voice", "en:0", "pitch", 60);
    ok(tv_voice_write(&deep) == ERROR_SUCCESS && deep.number == 1, "a voice is kept");
    ok(count(NULL) == base + 1, "and SAPI has it at once");
    t = voice_named(L"OpenTV Deep Voice (American English)");
    ok(t != NULL, "by its name, with ours before it and the language after");
    if (t == NULL)
        return 1;
    ok(text_is(t, L"Attributes", L"Name", L"OpenTV Deep Voice (American English)")
       && text_is(t, L"Attributes", L"Language", L"409")
       && text_is(t, L"Attributes", L"Gender", L"Male")
       && text_is(t, L"Attributes", L"Age", L"Adult")
       && text_is(t, L"Attributes", L"Vendor", L"OpenTV"), "its attributes are the base's");
    ok(SUCCEEDED(ISpVoice_SetVoice(s.voice, t)), "SAPI takes it");
    slot = tvtts_define_voice(3, deep.like, deep.values, tvtts_voice_param_count());
    ok(matches(&s, L"Hello there, my friend.", slot, L"Hello there, my friend."),
       "and it says what the library says with those settings");

    /* a program keeps a voice by its id */
    id = NULL;
    ISpObjectToken_GetId(t, &id);
    printf("     %ls\n", id ? id : L"(no id)");
    again = NULL;
    ok(id != NULL
       && SUCCEEDED(CoCreateInstance(&CLSID_SpObjectToken, NULL, CLSCTX_ALL,
                                     &IID_ISpObjectToken, (void **)&again))
       && SUCCEEDED(ISpObjectToken_SetId(again, NULL, id, FALSE))
       && text_is(again, NULL, NULL, L"OpenTV Deep Voice (American English)"),
       "a program that kept its id finds it again by that");
    ok(again != NULL && SUCCEEDED(ISpVoice_SetVoice(s.voice, again))
       && matches(&s, L"One more time.", slot, L"One more time."), "and speaks with it");
    if (again != NULL)
        ISpObjectToken_Release(again);

    ok(count(L"Gender=Male;Language=409") == 14
       && count(L"Vendor=OpenTV;Name=OpenTV Deep Voice (American English)") == 1,
       "it is found by what it is as well");
    high = make(L"\x5c0f\x4e50 \x00e9t\x00e9", "fr:8", "head", 80);
    ok(tv_voice_write(&high) == ERROR_SUCCESS && high.number == 2, "a second, in French");
    ISpObjectToken_Release(t);
    t = voice_named(L"OpenTV \x5c0f\x4e50 \x00e9t\x00e9 (French)");
    ok(t != NULL && text_is(t, L"Attributes", L"Language", L"40c")
       && text_is(t, L"Attributes", L"Gender", L"Female"),
       "whatever letters its name is in");

    /* changed while it is in use */
    deep.values[param("pitch")] = 200;
    deep.values[param("head")] = 80;
    ok(tv_voice_write(&deep) == ERROR_SUCCESS && deep.number == 1 && tv_voice_read(1, &v)
       && memcmp(v.values, deep.values, sizeof v.values) == 0, "a voice is changed");
    slot = tvtts_define_voice(3, deep.like, deep.values, tvtts_voice_param_count());
    ok(matches(&s, L"Hello there, my friend.", slot, L"Hello there, my friend."),
       "and a program that has it speaks as it is now");
    if (t != NULL)
        ISpObjectToken_Release(t);

    /* --- how soon --- */
    {
        ULONG n;
        short *a = said(&s, L"\nHello there.", &n);

        ok(a != NULL && n > 0 && a[0] != 0, "it begins with the first sound, and no silence before it");
        free(a);
    }

    /* --- the dictionary --- */
    ok(tv_dict_load(&d) && d.n == 0, "the dictionary begins with nothing in it");
    tv_dict_put(&d, -1, "*", 0, L"Zorblat", L"banana");
    tv_dict_put(&d, -1, "en", 0, L"et al.", L"and others");
    tv_dict_put(&d, -1, "en", TV_W_PHONEMES, L"tomato", L"T|MA1tO");
    tv_dict_put(&d, -1, "de", 0, L"friend", L"enemy");
    ok(tv_dict_save(&d) == ERROR_SUCCESS, "some words are kept");
    tv_dict_free(&d);
    ok(tv_dict_load(&d) && d.n == 4 && wcscmp(d.w[1].say, L"and others") == 0
       && d.w[2].flags == TV_W_PHONEMES && strcmp(d.w[3].lang, "de") == 0, "and are there again");
    ok(matches(&s, L"The zorblat, my friend, et  al.", slot, L"The banana, my friend, and others"),
       "a program that is running says them");
    ok(matches(&s, L"One tomato now.", slot, L"One \x1b[1IT|MA1tO\x1b[0I now."),
       "and phonemes in the middle of a sentence");
    ok(stopped_in_phonemes(&s, slot), "stopped in the middle of some, it goes on as before");
    tv_dict_free(&d);
    tv_dict_load(&d);
    while (d.n > 0)
        tv_dict_remove(&d, 0);
    ok(tv_dict_save(&d) == ERROR_SUCCESS && tv_dict_load(&d) && d.n == 0
       && matches(&s, L"The zorblat.", slot, L"The zorblat."), "and stops when they are taken out");

    /* --- seven at once in one language, where the library has room for four --- */
    {
        static Job job[AT_ONCE];
        HANDLE th[AT_ONCE];
        int good = 0;

        for (i = 0; i < AT_ONCE; i++) {
            WCHAR name[32];

            wsprintfW(name, L"Crowd %d", i);
            v = make(name, "en:0", "pitch", 70 + 40 * i);
            v.values[param("head")] = 80 + 8 * i;
            tv_voice_write(&v);
            wsprintfW(job[i].name, L"OpenTV Crowd %d (American English)", i);
            wsprintfW(job[i].text, L"This is voice number %d, speaking with some others.", i);
            job[i].rounds = 12;
            job[i].want = direct(11025, tvtts_define_voice(3, v.like, v.values,
                                                           tvtts_voice_param_count()), job[i].text);
        }
        ok(count(NULL) == base + 2 + AT_ONCE, "seven more voices are made");
        for (i = 0; i < AT_ONCE; i++)
            th[i] = (HANDLE)_beginthreadex(NULL, 0, speak_job, &job[i], 0, NULL);
        WaitForMultipleObjects(AT_ONCE, th, TRUE, INFINITE);
        for (i = 0; i < AT_ONCE; i++) {
            good += job[i].good;
            CloseHandle(th[i]);
            free(job[i].want.p);
        }
        printf("     %d of %d as they should be\n", good, AT_ONCE * 12);
        ok(good == AT_ONCE * 12, "and all speak at the same time, each as itself");
    }

    /* --- taking one away --- */
    slot = tvtts_define_voice(3, deep.like, deep.values, tvtts_voice_param_count());
    ok(tv_voice_delete(1) == ERROR_SUCCESS && count(NULL) == base + 1 + AT_ONCE,
       "a voice is deleted, and is not listed");
    ok(matches(&s, L"Still here.", slot, L"Still here."), "a program that is using it goes on");
    v = make(L"Another", "en:0", "pitch", 90);
    ok(tv_voice_write(&v) == ERROR_SUCCESS && v.number == 3 + AT_ONCE,
       "the next one does not get its number");
    again = NULL;
    ok(id != NULL && SUCCEEDED(CoCreateInstance(&CLSID_SpObjectToken, NULL, CLSCTX_ALL,
                                                &IID_ISpObjectToken, (void **)&again))
       && FAILED(ISpObjectToken_SetId(again, NULL, id, FALSE)),
       "and its id is nobody's, to a program that kept it");
    if (again != NULL)
        ISpObjectToken_Release(again);

    /* the person's default voice may have been the one that went */
    {
        ISpObjectTokenCategory *cat = NULL;
        Speaker other;

        CoCreateInstance(&CLSID_SpObjectTokenCategory, NULL, CLSCTX_ALL,
                         &IID_ISpObjectTokenCategory, (void **)&cat);
        ISpObjectTokenCategory_SetId(cat, SPCAT_VOICES, FALSE);
        t = voice_named(L"OpenTV Another (American English)");
        CoTaskMemFree(id);
        id = NULL;
        ISpObjectToken_GetId(t, &id);
        ok(SUCCEEDED(ISpObjectTokenCategory_SetDefaultTokenId(cat, id)), "a custom voice is made the default");
        ok(speaker(&other, 11025), "a program that chooses no voice starts");
        slot = tvtts_define_voice(3, v.like, v.values, tvtts_voice_param_count());
        ok(matches(&other, L"By default.", slot, L"By default."), "and has that one");
        speaker_done(&other);
        ISpObjectToken_Release(t);
        ISpObjectTokenCategory_Release(cat);
        tv_voice_delete(v.number);
        ok(speaker(&other, 11025), "with the default deleted, one starts all the same");
        a = said(&other, L"By default.", &n);
        ok(a != NULL && n > 5000, "and speaks with some other voice");
        free(a);
        speaker_done(&other);
    }
    CoTaskMemFree(id);

    /* what is no voice at all is left alone, and does no harm */
    {
        HKEY k;
        DWORD x = 0x7fffffff;

        RegCreateKeyExW(HKEY_CURRENT_USER, TV_USER_KEY L"\\Voices\\77", 0, NULL, 0, KEY_WRITE,
                        NULL, &k, NULL);
        RegSetValueExW(k, L"Name", 0, REG_SZ, (const BYTE *)L"From tomorrow", 28);
        RegSetValueExW(k, L"Base", 0, REG_SZ, (const BYTE *)L"xx:3", 10);
        RegCloseKey(k);
        RegCreateKeyExW(HKEY_CURRENT_USER, TV_USER_KEY L"\\Voices\\78\\Settings", 0, NULL, 0,
                        KEY_WRITE, NULL, &k, NULL);
        RegSetValueExW(k, L"pitch", 0, REG_DWORD, (const BYTE *)&x, 4);
        RegSetValueExW(k, L"head", 0, REG_SZ, (const BYTE *)L"big", 8);
        RegCloseKey(k);
        RegCreateKeyExW(HKEY_CURRENT_USER, TV_USER_KEY L"\\Voices\\78", 0, NULL, 0, KEY_WRITE,
                        NULL, &k, NULL);
        RegSetValueExW(k, L"Name", 0, REG_SZ, (const BYTE *)L"Far\x1b\tout", 18);
        RegSetValueExW(k, L"Base", 0, REG_SZ, (const BYTE *)L"en:0", 10);
        RegCloseKey(k);
        RegCreateKeyExW(HKEY_CURRENT_USER, TV_USER_KEY L"\\Voices\\junk", 0, NULL, 0, KEY_WRITE,
                        NULL, &k, NULL);
        RegCloseKey(k);
        n = (ULONG)tv_voices(numbers, 8);
        t = voice_named(L"OpenTV Far out (American English)");
        ok(t != NULL && tv_voice_read(78, &v) && v.values[param("pitch")] == 500
           && v.values[param("head")] == 100 && !tv_voice_read(77, &v),
           "nonsense in the registry is taken to the nearest sense, or left out");
        if (t != NULL)
            ISpObjectToken_Release(t);
    }

    speaker_done(&s);
    ok(SUCCEEDED(unreg()), "unregistering succeeds");
    ok(count(NULL) == 0, "and SAPI has no voices of ours, the custom ones included");

    RegOverridePredefKey(HKEY_CURRENT_USER, NULL);
    RegOverridePredefKey(HKEY_LOCAL_MACHINE, NULL);
    printf("\n%d checks, %s\n", g_ran, g_fail ? "FAILED" : "all passed");
    fflush(stdout);
    /* COM still has the classes, and the DLL is about to go: nothing to tidy that way */
    TerminateProcess(GetCurrentProcess(), g_fail ? 1 : 0);
    return 0;
}
