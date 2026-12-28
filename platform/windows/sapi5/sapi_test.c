/*
 * The SAPI 5 server, driven without SAPI.
 *
 * A registered voice can only be tested by registering it, which writes to
 * HKEY_LOCAL_MACHINE and changes what every other program on the machine sees.
 * Nothing here needs that: a COM in-process server is reachable through its own
 * DllGetClassObject, so this loads the DLL, asks it for the class factory and
 * drives ISpTTSEngine with a site and a token of its own.  No registry, no
 * CoCreateInstance, no administrator.
 *
 * That covers the part most likely to be wrong.  If Speak and GetOutputFormat
 * were transposed in the vtable -- the trap sapi_ddk.h is written around --
 * these calls would land on the wrong method and the first one would fail here
 * rather than inside somebody's word processor.
 *
 * What it cannot cover is SAPI's own half: that the tokens are where SAPI looks
 * and that it hands us fragments shaped the way we expect.  docs/SAPI5.md says
 * how to check that by hand once the DLL is registered.
 */
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#define INITGUID
#include <windows.h>
#include <initguid.h>
#include <stdio.h>
#include <string.h>

#include "sapi_ddk.h"

DEFINE_GUID(CLSID_OpenTVEngine,
            0xc9b0b616, 0x4c0f, 0x45ac, 0xb4,0x35, 0xde,0x58,0x66,0xe7,0x5b,0x2e);

static int g_fail;

static void ok(int cond, const char *what)
{
    printf("%-58s %s\n", what, cond ? "ok" : "FAIL");
    if (!cond)
        g_fail++;
}

/* ---- a token that answers one question ----------------------------------- */
/*
 * The engine asks a token for OpenTVVoice and nothing else, so only the three
 * IUnknown methods and GetStringValue are filled in.  The rest of the vtable
 * stays null: this is the only caller, and it does not touch them.
 */

typedef struct {
    ISpObjectToken iface;
    LONG refs;
    int voice;
} FakeToken;

static HRESULT STDMETHODCALLTYPE ft_QI(ISpObjectToken *This, REFIID riid,
                                       void **ppv)
{
    (void)riid;
    *ppv = This;
    return S_OK;
}

static ULONG STDMETHODCALLTYPE ft_AddRef(ISpObjectToken *This)
{
    return (ULONG)InterlockedIncrement(&((FakeToken *)This)->refs);
}

static ULONG STDMETHODCALLTYPE ft_Release(ISpObjectToken *This)
{
    return (ULONG)InterlockedDecrement(&((FakeToken *)This)->refs);
}

/* widl retypes an inherited method's This to the derived interface, so this
 * takes ISpObjectToken even though GetStringValue comes from ISpDataKey. */
static HRESULT STDMETHODCALLTYPE ft_GetStringValue(ISpObjectToken *This,
                                                   LPCWSTR name,
                                                   LPWSTR *value)
{
    FakeToken *t = (FakeToken *)This;
    WCHAR *out;
    if (wcscmp(name, L"OpenTVVoice") != 0)
        return E_INVALIDARG;
    /* The engine frees this with CoTaskMemFree, so it must come from there. */
    out = (WCHAR *)CoTaskMemAlloc(16 * sizeof(WCHAR));
    if (!out)
        return E_OUTOFMEMORY;
    _snwprintf(out, 16, L"%d", t->voice);
    *value = out;
    return S_OK;
}

static ISpObjectTokenVtbl g_token_vtbl = {
    .QueryInterface = ft_QI,
    .AddRef = ft_AddRef,
    .Release = ft_Release,
    .GetStringValue = ft_GetStringValue
};

/* ---- a site that records what it is given -------------------------------- */

typedef struct {
    ISpTTSEngineSite iface;
    LONG   refs;
    ULONG  bytes;          /* audio written */
    int    events;         /* events queued */
    long   rate;
    USHORT volume;
    DWORD  actions;        /* what GetActions will answer */
    int    abort_after;    /* bytes after which to start answering ABORT */
    WCHAR  last_mark[64];  /* the most recent bookmark name */
    long   last_mark_num;
    ULONGLONG last_offset;
} FakeSite;

static HRESULT STDMETHODCALLTYPE fs_QI(ISpTTSEngineSite *This, REFIID riid,
                                       void **ppv)
{
    (void)riid;
    *ppv = This;
    return S_OK;
}

static ULONG STDMETHODCALLTYPE fs_AddRef(ISpTTSEngineSite *This)
{
    return (ULONG)InterlockedIncrement(&((FakeSite *)This)->refs);
}

static ULONG STDMETHODCALLTYPE fs_Release(ISpTTSEngineSite *This)
{
    return (ULONG)InterlockedDecrement(&((FakeSite *)This)->refs);
}

static HRESULT STDMETHODCALLTYPE fs_AddEvents(ISpTTSEngineSite *This,
                                              const SPEVENT *ev, ULONG n)
{
    FakeSite *s = (FakeSite *)This;
    ULONG i;
    for (i = 0; i < n; i++) {
        s->events++;
        if (ev[i].eEventId == SPEI_TTS_BOOKMARK) {
            const WCHAR *name = (const WCHAR *)ev[i].lParam;
            s->last_mark_num = (long)(LONG_PTR)ev[i].wParam;
            s->last_offset = ev[i].ullAudioStreamOffset;
            if (name)
                _snwprintf(s->last_mark, 64, L"%s", name);
        }
    }
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE fs_GetEventInterest(ISpTTSEngineSite *This,
                                                     ULONGLONG *interest)
{
    (void)This;
    *interest = SPFEI(SPEI_TTS_BOOKMARK);
    return S_OK;
}

static DWORD STDMETHODCALLTYPE fs_GetActions(ISpTTSEngineSite *This)
{
    FakeSite *s = (FakeSite *)This;
    if (s->abort_after && s->bytes >= (ULONG)s->abort_after)
        return SPVES_ABORT;
    return s->actions;
}

static HRESULT STDMETHODCALLTYPE fs_Write(ISpTTSEngineSite *This,
                                          const void *buf, ULONG cb,
                                          ULONG *wrote)
{
    FakeSite *s = (FakeSite *)This;
    (void)buf;
    s->bytes += cb;
    if (wrote)
        *wrote = cb;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE fs_GetRate(ISpTTSEngineSite *This, long *r)
{
    *r = ((FakeSite *)This)->rate;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE fs_GetVolume(ISpTTSEngineSite *This,
                                              USHORT *v)
{
    *v = ((FakeSite *)This)->volume;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE fs_GetSkipInfo(ISpTTSEngineSite *This,
                                                SPVSKIPTYPE *type, long *n)
{
    (void)This;
    *type = SPVST_SENTENCE;
    *n = 0;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE fs_CompleteSkip(ISpTTSEngineSite *This,
                                                 long n)
{
    (void)This;
    (void)n;
    return S_OK;
}

static ISpTTSEngineSiteVtbl g_site_vtbl = {
    fs_QI, fs_AddRef, fs_Release,
    fs_AddEvents, fs_GetEventInterest,
    fs_GetActions, fs_Write, fs_GetRate, fs_GetVolume,
    fs_GetSkipInfo, fs_CompleteSkip
};

static void site_init(FakeSite *s)
{
    memset(s, 0, sizeof *s);
    s->iface.lpVtbl = &g_site_vtbl;
    s->refs = 1;
    s->volume = 100;
    s->rate = 0;
    s->actions = SPVES_CONTINUE;
}

/* ---- fragments ------------------------------------------------------------ */

static void frag_init(SPVTEXTFRAG *f, const WCHAR *text, SPVACTIONS action)
{
    memset(f, 0, sizeof *f);
    f->State.eAction = action;
    f->State.Volume = 100;
    f->pTextStart = text;
    f->ulTextLen = text ? (ULONG)wcslen(text) : 0;
}

/* ---- a registry of our own ----------------------------------------------- */

/*
 * What the test writes, and what the person has chosen in OpenTV Settings, are both in
 * HKEY_CURRENT_USER.  So that the one is not written to and the other makes no
 * difference, this process has a file of its own in its place.
 */
static int own_registry(void)
{
    const WCHAR *file = sizeof(void *) == 8 ? L"build\\check\\sapi_test64.hive"
                                            : L"build\\check\\sapi_test32.hive";
    WCHAR path[MAX_PATH];
    HKEY mine;

    if (!GetFullPathNameW(file, MAX_PATH, path, NULL))
        return 0;
    DeleteFileW(path);
    return RegLoadAppKeyW(path, &mine, KEY_ALL_ACCESS, 0, 0) == ERROR_SUCCESS
        && RegOverridePredefKey(HKEY_CURRENT_USER, mine) == ERROR_SUCCESS;
}

/* ---- reading back what was registered ------------------------------------ */

#define TEST_ROOT L"Software\\OpenTV\\RegistrationTest\\"
#define TOKENS    L"SOFTWARE\\Microsoft\\Speech\\Voices\\Tokens\\"

/* The value at HKCU\<test root>\<subkey>, or NULL if it is not there. */
static const WCHAR *reg_str(const WCHAR *subkey, const WCHAR *value)
{
    static WCHAR buf[512];
    WCHAR path[512];
    HKEY k;
    DWORD n = sizeof buf, type = 0;
    LONG rc;

    path[0] = 0;
    wcsncat(path, TEST_ROOT, 500);
    wcsncat(path, subkey, 500);
    if (RegOpenKeyExW(HKEY_CURRENT_USER, path, 0, KEY_READ, &k)
        != ERROR_SUCCESS)
        return NULL;
    rc = RegQueryValueExW(k, value, NULL, &type, (BYTE *)buf, &n);
    RegCloseKey(k);
    if (rc != ERROR_SUCCESS || type != REG_SZ)
        return NULL;
    buf[(n / sizeof(WCHAR)) < 511 ? n / sizeof(WCHAR) : 511] = 0;
    return buf;
}

static int reg_is(const WCHAR *subkey, const WCHAR *value, const WCHAR *want)
{
    const WCHAR *got = reg_str(subkey, value);
    return got && wcscmp(got, want) == 0;
}

/* Write a value at HKCU\<test root>\<subkey>, as something else would have. */
static int reg_put(const WCHAR *subkey, const WCHAR *value, const WCHAR *data)
{
    WCHAR path[512];
    HKEY k;
    LONG rc;

    path[0] = 0;
    wcsncat(path, TEST_ROOT, 500);
    wcsncat(path, subkey, 500);
    if (RegCreateKeyExW(HKEY_CURRENT_USER, path, 0, NULL, 0, KEY_WRITE, NULL,
                        &k, NULL) != ERROR_SUCCESS)
        return 0;
    rc = RegSetValueExW(k, value, 0, REG_SZ, (const BYTE *)data,
                        (DWORD)((wcslen(data) + 1) * sizeof(WCHAR)));
    RegCloseKey(k);
    return rc == ERROR_SUCCESS;
}

/*
 * The first voice registered under this LCID, or -1.  Resolving a voice this
 * way rather than by number is the point: it ties the registered language to
 * the voice behind it, so one registered under the wrong LCID fails the test
 * instead of quietly passing on another voice's audio.
 */
static int voice_for_lcid(const WCHAR *lcid)
{
    WCHAR path[512], sub[256], rel[512];
    HKEY k;
    DWORD i, n;
    int found = -1;

    path[0] = 0;
    wcsncat(path, TEST_ROOT, 500);
    wcsncat(path, TOKENS, 500);
    if (RegOpenKeyExW(HKEY_CURRENT_USER, path, 0, KEY_READ, &k)
        != ERROR_SUCCESS)
        return -1;
    for (i = 0; found < 0; i++) {
        const WCHAR *got;

        n = 256;
        if (RegEnumKeyExW(k, i, sub, &n, NULL, NULL, NULL, NULL)
            != ERROR_SUCCESS)
            break;
        rel[0] = 0;
        wcsncat(rel, TOKENS, 500);
        wcsncat(rel, sub, 500);
        wcsncat(rel, L"\\Attributes", 500);
        got = reg_str(rel, L"Language");
        if (!got || wcscmp(got, lcid) != 0)
            continue;
        rel[0] = 0;
        wcsncat(rel, TOKENS, 500);
        wcsncat(rel, sub, 500);
        got = reg_str(rel, L"OpenTVVoice");
        if (got) {
            int v = 0;
            const WCHAR *q = got;

            while (*q >= L'0' && *q <= L'9')
                v = v * 10 + (int)(*q++ - L'0');
            found = v;
        }
    }
    RegCloseKey(k);
    return found;
}

/* ---- the test ------------------------------------------------------------- */

typedef HRESULT (__stdcall *GetClassObjectFn)(REFCLSID, REFIID, void **);

static ISpTTSEngine *make_engine(GetClassObjectFn dgco, FakeToken *token)
{
    IClassFactory *factory = NULL;
    ISpTTSEngine *engine = NULL;
    ISpObjectWithToken *with = NULL;
    HRESULT hr;

    hr = dgco(&CLSID_OpenTVEngine, &IID_IClassFactory, (void **)&factory);
    if (FAILED(hr) || !factory) {
        printf("DllGetClassObject failed: 0x%08lx\n", (unsigned long)hr);
        return NULL;
    }
    hr = factory->lpVtbl->CreateInstance(factory, NULL, &IID_ISpTTSEngine,
                                        (void **)&engine);
    factory->lpVtbl->Release(factory);
    if (FAILED(hr) || !engine) {
        printf("CreateInstance failed: 0x%08lx\n", (unsigned long)hr);
        return NULL;
    }

    hr = engine->lpVtbl->QueryInterface(engine, &IID_ISpObjectWithToken,
                                        (void **)&with);
    if (FAILED(hr) || !with) {
        printf("no ISpObjectWithToken: 0x%08lx\n", (unsigned long)hr);
        engine->lpVtbl->Release(engine);
        return NULL;
    }
    hr = with->lpVtbl->SetObjectToken(with, &token->iface);
    with->lpVtbl->Release(with);
    if (FAILED(hr)) {
        printf("SetObjectToken failed: 0x%08lx\n", (unsigned long)hr);
        engine->lpVtbl->Release(engine);
        return NULL;
    }
    return engine;
}

int main(int argc, char **argv)
{
    const char *dll = argc > 1 ? argv[1] : "build/bin/tvsapi64.dll";
    HMODULE mod;
    GetClassObjectFn dgco;
    HRESULT (__stdcall *can_unload)(void);
    FakeToken token;
    FakeSite site;
    ISpTTSEngine *engine;
    SPVTEXTFRAG f[3];
    GUID id;
    WAVEFORMATEX *wf = NULL;
    ULONG plain, with_mark;
    HRESULT hr;

    if (!own_registry()) {
        printf("no registry of our own to be had, so nothing was tried\n");
        return 1;
    }
    CoInitializeEx(NULL, COINIT_MULTITHREADED);

    mod = LoadLibraryA(dll);
    if (!mod) {
        printf("cannot load %s (%lu)\n", dll, GetLastError());
        return 1;
    }
    dgco = (GetClassObjectFn)(void *)GetProcAddress(mod, "DllGetClassObject");
    can_unload = (HRESULT (__stdcall *)(void))(void *)
                 GetProcAddress(mod, "DllCanUnloadNow");
    ok(dgco != NULL, "DllGetClassObject is exported");
    ok(can_unload != NULL, "DllCanUnloadNow is exported");
    if (!dgco || !can_unload)
        return 1;

    ok(can_unload() == S_OK, "nothing outstanding, so the DLL can unload");

    /* --- the class, the token and the engine --- */
    memset(&token, 0, sizeof token);
    token.iface.lpVtbl = &g_token_vtbl;
    token.refs = 1;
    token.voice = 0;                     /* Peter */

    engine = make_engine(dgco, &token);
    ok(engine != NULL, "the engine is created and takes its token");
    if (!engine)
        return 1;
    ok(can_unload() == S_FALSE, "with an object alive it cannot unload");

    /* --- GetOutputFormat.  If the vtable were transposed this lands on
     *     Speak, with five arguments where four were passed. --- */
    hr = engine->lpVtbl->GetOutputFormat(engine, NULL, NULL, &id, &wf);
    ok(SUCCEEDED(hr) && wf != NULL, "GetOutputFormat answers");
    if (wf) {
        ok(memcmp(&id, &SPDFID_WaveFormatEx, sizeof id) == 0,
           "  the format id is SPDFID_WaveFormatEx");
        ok(wf->wFormatTag == WAVE_FORMAT_PCM, "  PCM");
        ok(wf->nChannels == 1, "  mono");
        ok(wf->wBitsPerSample == 16, "  16-bit");
        ok(wf->nSamplesPerSec == 11025, "  11025 Hz, the engine's own rate");
        ok(wf->nBlockAlign == 2 && wf->nAvgBytesPerSec == 11025 * 2,
           "  the derived fields agree");
        CoTaskMemFree(wf);
    }

    /* --- plain text --- */
    site_init(&site);
    frag_init(&f[0], L"One two three.", SPVA_Speak);
    hr = engine->lpVtbl->Speak(engine, 0, &SPDFID_WaveFormatEx, NULL, &f[0],
                               &site.iface);
    ok(SUCCEEDED(hr), "Speak succeeds on plain text");
    ok(site.bytes > 4000, "  it wrote audio");
    plain = site.bytes;

    /* --- a bookmark, the way a screen reader sends one ---
     * word, bookmark, word: the bookmark's own text is its NAME and must not
     * be spoken, and the two words must not run together. */
    site_init(&site);
    frag_init(&f[0], L"One", SPVA_Speak);
    frag_init(&f[1], L"xyzzy", SPVA_Bookmark);
    frag_init(&f[2], L"two three.", SPVA_Speak);
    f[0].pNext = &f[1];
    f[1].pNext = &f[2];
    hr = engine->lpVtbl->Speak(engine, 0, &SPDFID_WaveFormatEx, NULL, &f[0],
                               &site.iface);
    ok(SUCCEEDED(hr), "Speak succeeds with a bookmark between two words");
    ok(site.events == 1, "  exactly one event was queued");
    ok(wcscmp(site.last_mark, L"xyzzy") == 0,
       "  the event carries the bookmark's name");
    ok(site.last_mark_num == 0, "  a non-numeric name reports zero");
    ok(site.last_offset > 0 && site.last_offset < site.bytes,
       "  its offset falls inside the audio, not at either end");
    with_mark = site.bytes;

    /* "xyzzy" spoken aloud would add roughly its own length again; the two
     * renders should instead be within a fifth of each other. */
    ok(with_mark > plain / 2 && with_mark < plain * 3 / 2,
       "  the bookmark's name was not spoken");

    /* --- a numeric bookmark, which is what <bookmark mark='7'/> gives --- */
    site_init(&site);
    frag_init(&f[0], L"7", SPVA_Bookmark);
    frag_init(&f[1], L"Hello.", SPVA_Speak);
    f[0].pNext = &f[1];
    hr = engine->lpVtbl->Speak(engine, 0, &SPDFID_WaveFormatEx, NULL, &f[0],
                               &site.iface);
    ok(SUCCEEDED(hr) && site.last_mark_num == 7,
       "a numeric bookmark reports its number");

    /* --- abort part way through --- */
    site_init(&site);
    site.abort_after = 2000;
    frag_init(&f[0], L"One two three four five six seven eight nine ten.",
              SPVA_Speak);
    hr = engine->lpVtbl->Speak(engine, 0, &SPDFID_WaveFormatEx, NULL, &f[0],
                               &site.iface);
    ok(SUCCEEDED(hr), "an aborted Speak still returns success");
    ok(site.bytes < plain * 4, "  and it stopped early");

    /* --- silence --- */
    site_init(&site);
    frag_init(&f[0], L"", SPVA_Silence);
    f[0].State.SilenceMSecs = 500;
    frag_init(&f[1], L"After.", SPVA_Speak);
    f[0].pNext = &f[1];
    hr = engine->lpVtbl->Speak(engine, 0, &SPDFID_WaveFormatEx, NULL, &f[0],
                               &site.iface);
    ok(SUCCEEDED(hr), "a silence fragment is accepted");
    ok(site.bytes > 11025 * 2 / 4, "  and lengthens the audio");

    /* --- an empty list, which SAPI does send --- */
    site_init(&site);
    frag_init(&f[0], L"", SPVA_Speak);
    hr = engine->lpVtbl->Speak(engine, 0, &SPDFID_WaveFormatEx, NULL, &f[0],
                               &site.iface);
    ok(SUCCEEDED(hr) && site.bytes == 0, "an empty fragment says nothing");

    engine->lpVtbl->Release(engine);
    ok(can_unload() == S_OK, "after the last release it can unload again");
    ok(token.refs == 1, "the engine let go of the token");


    /* --- a token that is not ours --- */
    {
        FakeToken bad;
        IClassFactory *factory = NULL;
        ISpObjectWithToken *with = NULL;
        memset(&bad, 0, sizeof bad);
        bad.iface.lpVtbl = &g_token_vtbl;
        bad.refs = 1;
        bad.voice = 9999;

        if (SUCCEEDED(dgco(&CLSID_OpenTVEngine, &IID_IClassFactory,
                           (void **)&factory)) && factory) {
            if (SUCCEEDED(factory->lpVtbl->CreateInstance(
                    factory, NULL, &IID_ISpObjectWithToken, (void **)&with))
                && with) {
                ok(FAILED(with->lpVtbl->SetObjectToken(with, &bad.iface)),
                   "a token naming no voice we have is refused");
                with->lpVtbl->Release(with);
            }
            factory->lpVtbl->Release(factory);
        }
    }

    /* --- an unknown class --- */
    {
        GUID other = CLSID_OpenTVEngine;
        void *p = NULL;
        other.Data1 ^= 1;
        ok(dgco(&other, &IID_IClassFactory, &p) == CLASS_E_CLASSNOTAVAILABLE,
           "another CLSID is turned away");
    }

    /*
     * What DllRegisterServer writes.  OPENTV_SAPI_TEST_HIVE sends it to
     * HKEY_CURRENT_USER under a key of ours, so this checks the real
     * registration path -- key names, labels, attributes -- without an
     * administrator and without disturbing the machine's actual voice list.
     */
    {
        HRESULT (__stdcall *reg)(void) = (HRESULT (__stdcall *)(void))(void *)
            GetProcAddress(mod, "DllRegisterServer");
        HRESULT (__stdcall *unreg)(void) = (HRESULT (__stdcall *)(void))(void *)
            GetProcAddress(mod, "DllUnregisterServer");

        SetEnvironmentVariableW(L"OPENTV_SAPI_TEST_HIVE", L"1");

        /*
         * What an older build leaves behind.  Registration writes a token per
         * voice the library has now, so a voice an older build had and this
         * one does not keeps its token -- still naming this server, and still
         * carrying a voice number that may now be another voice's.  When
         * Japanese was shelved, ten such tokens named what had become the
         * British voices.  So registering has to take out every token whose
         * CLSID is ours, by the CLSID, and leave another vendor's alone.  The
         * planted voice is one no build has had, so this holds whatever
         * languages a build carries.
         */
        {
            WCHAR clsid[64];

            ok(StringFromGUID2(&CLSID_OpenTVEngine, clsid, 64) > 0
               && reg_put(TOKENS L"OpenTV Retired 411", NULL,
                          L"OpenTV Retired (Japanese)")
               && reg_put(TOKENS L"OpenTV Retired 411", L"CLSID", clsid)
               && reg_put(TOKENS L"OpenTV Retired 411", L"OpenTVVoice", L"22")
               && reg_put(TOKENS L"Elsewhere Voice", L"CLSID",
                          L"{00000000-0000-0000-0000-000000000001}"),
               "a stale token of ours and another vendor's are planted");
        }
        ok(reg && unreg && SUCCEEDED(reg()),
           "DllRegisterServer succeeds into the test hive");
        ok(reg_str(TOKENS L"OpenTV Retired 411", NULL) == NULL,
           "  and takes out the token an older build left for a voice it "
           "no longer has");
        ok(reg_is(TOKENS L"Elsewhere Voice", L"CLSID",
                  L"{00000000-0000-0000-0000-000000000001}"),
           "  but leaves another server's token alone");

        ok(reg_is(TOKENS L"OpenTV Peter 409", NULL,
                  L"OpenTV Peter (American English)"),
           "  voice 0's token is named OpenTV Peter (American English)");
        ok(reg_is(TOKENS L"OpenTV Peter 409", L"OpenTVVoice", L"0"),
           "  and carries the voice number the engine reads back");
        ok(reg_str(TOKENS L"OpenTV Peter 409", L"CLSID") != NULL,
           "  and the CLSID of this server");
        {
            /* reg_str hands back one static buffer, so the CLSID has to be
             * copied before it is used to look anything else up. */
            WCHAR clsid[64], path[256];
            const WCHAR *got = reg_str(TOKENS L"OpenTV Peter 409", L"CLSID");
            clsid[0] = 0;
            if (got)
                wcsncat(clsid, got, 60);
            path[0] = 0;
            wcsncat(path, L"SOFTWARE\\Classes\\CLSID\\", 200);
            wcsncat(path, clsid, 200);
            ok(reg_is(path, NULL, L"OpenTV speech engine"),
               "  the class registers as \"OpenTV speech engine\"");
            wcsncat(path, L"\\InprocServer32", 200);
            ok(reg_is(path, L"ThreadingModel", L"Both"),
               "  and its server is threading model Both");
            {
                /*
                 * The default value is the server's own path: the file
                 * CoCreateInstance loads.  Nothing looked at it before, and
                 * it is the one thing registration can get wrong that still
                 * leaves every voice listed -- a DLL that does not know its
                 * own module handle writes the path of whatever EXE called
                 * DllRegisterServer, so the voices appear and none can be
                 * created.  That is what "This voice cannot be played" is.
                 */
                const WCHAR *srv = reg_str(path, NULL);
                const WCHAR *end = srv;
                int isdll = 0;

                if (srv) {
                    while (*end)
                        end++;
                    if (end - srv > 4) {
                        const WCHAR *ext = end - 4;
                        isdll = ext[0] == L'.'
                            && (ext[1] == L'd' || ext[1] == L'D')
                            && (ext[2] == L'l' || ext[2] == L'L')
                            && (ext[3] == L'l' || ext[3] == L'L');
                    }
                }
                ok(isdll, "  and its server is a DLL, not the caller's EXE");
            }
        }
        /* the voices that people have made, which SAPI asks another class for */
        {
            static const WCHAR list[] = L"{5A791D58-4970-4D8C-88AB-3307A1E9B930}";
            WCHAR path[256];

            ok(reg_is(L"SOFTWARE\\Microsoft\\Speech\\Voices\\TokenEnums\\OpenTV", L"CLSID", list),
               "  SAPI is told which class has any custom voices");
            path[0] = 0;
            wcsncat(path, L"SOFTWARE\\Classes\\CLSID\\", 200);
            wcsncat(path, list, 200);
            ok(reg_is(path, NULL, L"OpenTV custom voices"), "  and that class is registered");
            wcsncat(path, L"\\InprocServer32", 200);
            ok(reg_is(path, L"ThreadingModel", L"Both") && reg_str(path, NULL) != NULL,
               "  with its server");
        }
        ok(reg_is(TOKENS L"OpenTV Peter 409\\Attributes", L"Name",
                  L"OpenTV Peter (American English)"),
           "  its Name attribute matches");
        ok(reg_is(TOKENS L"OpenTV Peter 409\\Attributes", L"Language", L"409"),
           "  American English is 409");
        ok(reg_is(TOKENS L"OpenTV Peter 409\\Attributes", L"Gender", L"Male"),
           "  Peter is male");
        ok(reg_is(TOKENS L"OpenTV Peter 409\\Attributes", L"Vendor", L"OpenTV"),
           "  the vendor is OpenTV");

        ok(reg_is(TOKENS L"OpenTV Wanda 409\\Attributes", L"Gender", L"Female"),
           "the last two voices of a language are the female ones");
        ok(reg_is(TOKENS L"OpenTV Grandpa Amos 409\\Attributes", L"Age",
                  L"Senior"),
           "voice 5 is the elderly one");
        ok(reg_is(TOKENS L"OpenTV Josefa 80a", NULL,
                  L"OpenTV Josefa (Latin American Spanish)"),
           "Spanish voices are labelled with their own language");
        ok(reg_is(TOKENS L"OpenTV Josefa 80a\\Attributes", L"Language",
                  L"80a"),
           "  and Spanish is 80a, whatever its DLL has");
        ok(reg_is(TOKENS L"OpenTV Piero 410", NULL,
                  L"OpenTV Piero (Italian)"),
           "Italian voices likewise");
        ok(reg_is(TOKENS L"OpenTV Licia 410\\Attributes", L"Gender",
                  L"Female"),
           "  Licia is female");
        /* The eleventh of each language is OpenTV's own.  They were all
         * registered as female until this looked. */
        ok(reg_is(TOKENS L"OpenTV Federico 410\\Attributes", L"Gender",
                  L"Male"),
           "  and Federico is male");
        ok(reg_is(TOKENS L"OpenTV Frank 409\\Attributes", L"Gender",
                  L"Male"),
           "  as Frank is");
        ok(reg_is(TOKENS L"OpenTV Kit 409\\Attributes", L"Age", L"Child") &&
           reg_is(TOKENS L"OpenTV Frank 409\\Attributes", L"Age", L"Adult"),
           "  and Kit is a child, which Frank is not");
        ok(reg_is(TOKENS L"OpenTV Wendy 409\\Attributes", L"Gender", L"Female") &&
           reg_is(TOKENS L"OpenTV Wendy 409\\Attributes", L"Age", L"Adult") &&
           reg_is(TOKENS L"OpenTV Harry 409\\Attributes", L"Gender", L"Male"),
           "  Wendy is a woman, and Harry a man");
        ok(reg_is(TOKENS L"OpenTV Karsten 407\\Attributes", L"Age", L"Child") &&
           reg_is(TOKENS L"OpenTV S\x00e9" L"bastien 40c\\Attributes", L"Age", L"Child") &&
           reg_is(TOKENS L"OpenTV Nadia 40c\\Attributes", L"Gender", L"Female"),
           "  and so they are in other languages");
        ok(reg_is(TOKENS L"OpenTV Dieter 407", NULL,
                  L"OpenTV Dieter (German)"),
           "German voices likewise");
        ok(reg_is(TOKENS L"OpenTV Marga 407\\Attributes", L"Gender",
                  L"Female"),
           "  Marga is female");
        /* There are two Franks, and it is the LCID that tells them apart. */
        ok(reg_is(TOKENS L"OpenTV Frank 407", NULL,
                  L"OpenTV Frank (German)") &&
           reg_is(TOKENS L"OpenTV Frank 409", NULL,
                  L"OpenTV Frank (American English)"),
           "  and the German Frank does not displace the English one");
        ok(reg_is(TOKENS L"OpenTV Didier 40c", NULL,
                  L"OpenTV Didier (French)"),
           "French voices likewise");
        ok(reg_is(TOKENS L"OpenTV J\x00e9r\x00f4me 40c", NULL,
                  L"OpenTV J\x00e9r\x00f4me (French)") &&
           reg_is(TOKENS L"OpenTV Fran\x00e7" L"ois 40c", NULL,
                  L"OpenTV Fran\x00e7" L"ois (French)"),
           "  with their accents");
        ok(reg_is(TOKENS L"OpenTV Jacqueline 40c\\Attributes", L"Gender",
                  L"Female"),
           "  Jacqueline is female");
        ok(reg_is(TOKENS L"OpenTV Fabrice 40c\\Attributes", L"Gender",
                  L"Male"),
           "  and Fabrice is male");

        /*
         * EVERY OTHER LANGUAGE, resolved from what registration just wrote.
         *
         * This case used to say `spanish.voice = 10`, commented "Pedro, if
         * Spanish is built in", and sat outside this block.  English has
         * ELEVEN voices now -- Frank was added -- so 10 is Frank and Spanish
         * starts at 11:
         * it had been exercising an English voice, and passed anyway, because
         * the only thing asserted was that some audio came out, which an
         * English voice saying "Hola, buenos dias" does perfectly well.  So
         * the Spanish path through this server was never covered.  Finding
         * each language's voice by the LCID it registered under is what keeps
         * that from happening again.
         */
        {
            /* Fixed strings rather than formatted ones: the 32-bit build
             * links a cut-down runtime with no __ms_vsnprintf behind
             * snprintf. */
            static const struct {
                const WCHAR *lcid;
                const WCHAR *text;
                const char  *found;
                const char  *spoke;
            } langs[] = {
                { L"80a", L"Hola, buenos dias.",
                  "Spanish is registered under its own LCID",
                  "  and the voice behind that token speaks" },
                { L"809", L"Good morning.",
                  "British English is registered under its own LCID",
                  "  and the voice behind that token speaks" },
                { L"410", L"Buongiorno a tutti.",
                  "Italian is registered under its own LCID",
                  "  and the voice behind that token speaks" },
                { L"407", L"Guten Tag zusammen.",
                  "German is registered under its own LCID",
                  "  and the voice behind that token speaks" },
                { L"40c", L"Bonjour \x00e0 tous.",
                  "French is registered under its own LCID",
                  "  and the voice behind that token speaks" },
            };
            size_t li;

            for (li = 0; li < sizeof langs / sizeof *langs; li++) {
                int voice = voice_for_lcid(langs[li].lcid);
                ISpTTSEngine *eng2;
                FakeToken tok;

                ok(voice >= 0, langs[li].found);
                if (voice < 0)
                    continue;

                memset(&tok, 0, sizeof tok);
                tok.iface.lpVtbl = &g_token_vtbl;
                tok.refs = 1;
                tok.voice = voice;
                eng2 = make_engine(dgco, &tok);
                if (!eng2) {
                    ok(0, langs[li].spoke);
                    continue;
                }
                site_init(&site);
                frag_init(&f[0], langs[li].text, SPVA_Speak);
                hr = eng2->lpVtbl->Speak(eng2, 0, &SPDFID_WaveFormatEx, NULL,
                                         &f[0], &site.iface);
                ok(SUCCEEDED(hr) && site.bytes > 4000, langs[li].spoke);
                eng2->lpVtbl->Release(eng2);
            }
        }

        /*
         * The languages the installer was told to install.  Registering again
         * with a choice takes out the rest, and "en-GB" is not "en".
         */
        ok(reg_put(L"SOFTWARE\\OpenTV", L"Languages", L"de en-GB")
           && SUCCEEDED(reg()),
           "registering with only German and British English chosen");
        ok(reg_str(TOKENS L"OpenTV Dieter 407", NULL) != NULL
           && reg_str(TOKENS L"OpenTV Nigel 809", NULL) != NULL,
           "  registers their voices");
        ok(reg_str(TOKENS L"OpenTV Peter 409", NULL) == NULL
           && reg_str(TOKENS L"OpenTV Josefa 80a", NULL) == NULL,
           "  and takes out the others', American English's included");

        ok(SUCCEEDED(unreg()), "DllUnregisterServer succeeds");
        ok(reg_str(TOKENS L"OpenTV Peter 409", NULL) == NULL,
           "  and takes the tokens out again");
        ok(reg_str(L"SOFTWARE\\Microsoft\\Speech\\Voices\\TokenEnums\\OpenTV", L"CLSID") == NULL
           && reg_str(L"SOFTWARE\\Classes\\CLSID\\{5A791D58-4970-4D8C-88AB-3307A1E9B930}", NULL) == NULL,
           "  and the class for custom voices");
        SetEnvironmentVariableW(L"OPENTV_SAPI_TEST_HIVE", NULL);
    }

    CoUninitialize();
    printf("\n%s\n", g_fail ? "FAILED" : "all SAPI server checks passed");
    return g_fail ? 1 : 0;
}
