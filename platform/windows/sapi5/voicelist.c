/*
 * The voices that people have made, for SAPI to list with the others.
 *
 * SAPI takes its voices from HKEY_LOCAL_MACHINE, where writing needs an administrator,
 * and it does not look in HKEY_CURRENT_USER.  But it also asks every class that is
 * named under Voices\TokenEnums for any more there are, which is how it has a sound
 * card in its list of outputs.  This is that class.  Each time a program asks for the
 * voices it reads what the person has made (settings.h) and answers with a token for
 * each, so a new voice is there without anything being registered.
 *
 * SAPI makes a token object out of anything that can be read like a registry key.  Here
 * that is an object of our own rather than a key of the person's, so that what is in the
 * token -- the class to load, above all -- is always this file's to say.
 */
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include <windows.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "settings.h"
#include "voicelist.h"

/* {5A791D58-4970-4D8C-88AB-3307A1E9B930} -- OpenTV's own, generated for it. */
const GUID CLSID_OpenTVVoices =
    { 0x5a791d58, 0x4970, 0x4d8c, { 0x88,0xab, 0x33,0x07,0xa1,0xe9,0xb9,0x30 } };

/* ---- a token's values, read as a registry key ---------------------------- */

typedef struct {
    ISpDataKey  iface;
    LONG        refs;
    int         attributes;     /* the key inside, rather than the token's own */
    WCHAR       number[12];
    TvDescribed is;
} Key;

static const ISpDataKeyVtbl g_key_vtbl;

static HRESULT key_create(const Key *like, int attributes, ISpDataKey **out)
{
    Key *k = (Key *)malloc(sizeof *k);

    if (k == NULL)
        return E_OUTOFMEMORY;
    *k = *like;
    k->iface.lpVtbl = (ISpDataKeyVtbl *)&g_key_vtbl;
    k->refs = 1;
    k->attributes = attributes;
    tv_objects(1);
    *out = &k->iface;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE key_QueryInterface(ISpDataKey *This, REFIID riid, void **ppv)
{
    if (ppv == NULL)
        return E_POINTER;
    *ppv = NULL;
    if (!tv_guid_eq(riid, &IID_IUnknown) && !tv_guid_eq(riid, &IID_ISpDataKey))
        return E_NOINTERFACE;
    *ppv = This;
    InterlockedIncrement(&((Key *)This)->refs);
    return S_OK;
}

static ULONG STDMETHODCALLTYPE key_AddRef(ISpDataKey *This)
{
    return (ULONG)InterlockedIncrement(&((Key *)This)->refs);
}

static ULONG STDMETHODCALLTYPE key_Release(ISpDataKey *This)
{
    LONG n = InterlockedDecrement(&((Key *)This)->refs);

    if (n == 0) {
        free(This);
        tv_objects(-1);
    }
    return (ULONG)n;
}

/* The value at `i` of the key, and its name; NULL past the last. */
static const WCHAR *key_value(const Key *k, ULONG i, const WCHAR **name)
{
    static WCHAR clsid[40];             /* the same one, whoever writes it */

    if (k->attributes) {
        switch (i) {
        case 0: *name = L"Name";     return k->is.label;
        case 1: *name = L"Language"; return k->is.language;
        case 2: *name = L"Gender";   return k->is.gender;
        case 3: *name = L"Age";      return k->is.age;
        case 4: *name = L"Vendor";   return TV_VENDOR;
        }
        return NULL;
    }
    switch (i) {
    case 0: *name = L"";                 return k->is.label;
    case 1: *name = SPTOKENVALUE_CLSID;
        StringFromGUID2(&CLSID_OpenTVEngine, clsid, 40);
        return clsid;
    case 2: *name = TV_CUSTOM_VALUE;     return k->number;
    }
    return NULL;
}

static HRESULT give(const WCHAR *s, LPWSTR *out)
{
    size_t size = (wcslen(s) + 1) * sizeof(WCHAR);

    *out = (WCHAR *)CoTaskMemAlloc(size);
    if (*out == NULL)
        return E_OUTOFMEMORY;
    memcpy(*out, s, size);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE key_GetStringValue(ISpDataKey *This, LPCWSTR want, LPWSTR *out)
{
    const WCHAR *name, *v;
    ULONG i;

    if (out == NULL)
        return E_POINTER;
    *out = NULL;
    for (i = 0; (v = key_value((Key *)This, i, &name)) != NULL; i++)
        if (lstrcmpiW(name, want != NULL ? want : L"") == 0)
            return give(v, out);
    return SPERR_NOT_FOUND;
}

static HRESULT STDMETHODCALLTYPE key_EnumValues(ISpDataKey *This, ULONG i, LPWSTR *out)
{
    const WCHAR *name;

    if (out == NULL)
        return E_POINTER;
    *out = NULL;
    if (key_value((Key *)This, i, &name) == NULL)
        return SPERR_NO_MORE_ITEMS;
    return give(name, out);
}

static HRESULT STDMETHODCALLTYPE key_OpenKey(ISpDataKey *This, LPCWSTR name, ISpDataKey **out)
{
    if (out == NULL || name == NULL)
        return E_POINTER;
    *out = NULL;
    if (((Key *)This)->attributes || lstrcmpiW(name, SPTOKENKEY_ATTRIBUTES) != 0)
        return SPERR_NOT_FOUND;
    return key_create((Key *)This, 1, out);
}

static HRESULT STDMETHODCALLTYPE key_EnumKeys(ISpDataKey *This, ULONG i, LPWSTR *out)
{
    if (out == NULL)
        return E_POINTER;
    *out = NULL;
    if (((Key *)This)->attributes || i != 0)
        return SPERR_NO_MORE_ITEMS;
    return give(SPTOKENKEY_ATTRIBUTES, out);
}

/* There is nothing else in it, and none of it can be changed. */
static HRESULT STDMETHODCALLTYPE key_GetData(ISpDataKey *This, LPCWSTR name, ULONG *size, BYTE *data)
{
    (void)This; (void)name; (void)size; (void)data;
    return SPERR_NOT_FOUND;
}

static HRESULT STDMETHODCALLTYPE key_GetDWORD(ISpDataKey *This, LPCWSTR name, DWORD *v)
{
    (void)This; (void)name; (void)v;
    return SPERR_NOT_FOUND;
}

static HRESULT STDMETHODCALLTYPE key_SetData(ISpDataKey *This, LPCWSTR name, ULONG size, const BYTE *data)
{
    (void)This; (void)name; (void)size; (void)data;
    return E_ACCESSDENIED;
}

static HRESULT STDMETHODCALLTYPE key_SetStringValue(ISpDataKey *This, LPCWSTR name, LPCWSTR v)
{
    (void)This; (void)name; (void)v;
    return E_ACCESSDENIED;
}

static HRESULT STDMETHODCALLTYPE key_SetDWORD(ISpDataKey *This, LPCWSTR name, DWORD v)
{
    (void)This; (void)name; (void)v;
    return E_ACCESSDENIED;
}

static HRESULT STDMETHODCALLTYPE key_CreateKey(ISpDataKey *This, LPCWSTR name, ISpDataKey **out)
{
    /* asked for with the intention of reading it, as often as not */
    return SUCCEEDED(key_OpenKey(This, name, out)) ? S_OK : E_ACCESSDENIED;
}

static HRESULT STDMETHODCALLTYPE key_Delete(ISpDataKey *This, LPCWSTR name)
{
    (void)This; (void)name;
    return E_ACCESSDENIED;
}

static const ISpDataKeyVtbl g_key_vtbl = {
    key_QueryInterface, key_AddRef, key_Release,
    key_SetData, key_GetData,
    key_SetStringValue, key_GetStringValue,
    key_SetDWORD, key_GetDWORD,
    key_OpenKey, key_CreateKey, key_Delete, key_Delete,
    key_EnumKeys, key_EnumValues
};

/* ---- the list ------------------------------------------------------------ */

typedef struct {
    IEnumSpObjectTokens iface;
    LONG                refs;
    ULONG               n, at;
    ISpObjectToken    **tokens;
} List;

static const IEnumSpObjectTokensVtbl g_list_vtbl;

static void digits(int v, WCHAR *out)
{
    WCHAR tmp[12];
    int n = 0;

    do {
        tmp[n++] = (WCHAR)('0' + v % 10);
        v /= 10;
    } while (v > 0);
    while (n > 0)
        *out++ = tmp[--n];
    *out = 0;
}

static HRESULT make_token(const TvCustom *v, ISpObjectToken **out)
{
    WCHAR id[160];
    Key like;
    ISpDataKey *key = NULL;
    ISpObjectTokenInit *init = NULL;
    HRESULT hr;

    *out = NULL;
    memset(&like, 0, sizeof like);
    digits(v->number, like.number);
    tv_describe(v->like, v->name, &like.is);
    wcscpy(id, SPCAT_VOICES L"\\TokenEnums\\OpenTV\\");
    wcscat(id, like.number);
    hr = key_create(&like, 0, &key);
    if (FAILED(hr))
        return hr;
    hr = CoCreateInstance(&CLSID_SpObjectToken, NULL, CLSCTX_INPROC_SERVER,
                          &IID_ISpObjectTokenInit, (void **)&init);
    if (SUCCEEDED(hr)) {
        hr = ISpObjectTokenInit_InitFromDataKey(init, SPCAT_VOICES, id, key);
        if (SUCCEEDED(hr))
            hr = ISpObjectTokenInit_QueryInterface(init, &IID_ISpObjectToken, (void **)out);
        ISpObjectTokenInit_Release(init);
    }
    ISpDataKey_Release(key);
    return hr;
}

static HRESULT STDMETHODCALLTYPE list_QueryInterface(IEnumSpObjectTokens *This, REFIID riid, void **ppv)
{
    if (ppv == NULL)
        return E_POINTER;
    *ppv = NULL;
    if (!tv_guid_eq(riid, &IID_IUnknown) && !tv_guid_eq(riid, &IID_IEnumSpObjectTokens))
        return E_NOINTERFACE;
    *ppv = This;
    InterlockedIncrement(&((List *)This)->refs);
    return S_OK;
}

static ULONG STDMETHODCALLTYPE list_AddRef(IEnumSpObjectTokens *This)
{
    return (ULONG)InterlockedIncrement(&((List *)This)->refs);
}

static ULONG STDMETHODCALLTYPE list_Release(IEnumSpObjectTokens *This)
{
    List *l = (List *)This;
    LONG n = InterlockedDecrement(&l->refs);

    if (n == 0) {
        ULONG i;

        for (i = 0; i < l->n; i++)
            ISpObjectToken_Release(l->tokens[i]);
        free(l->tokens);
        free(l);
        tv_objects(-1);
    }
    return (ULONG)n;
}

static List *list_new(ULONG room)
{
    List *l = (List *)calloc(1, sizeof *l);

    if (l != NULL && room > 0) {
        l->tokens = (ISpObjectToken **)calloc(room, sizeof *l->tokens);
        if (l->tokens == NULL) {
            free(l);
            l = NULL;
        }
    }
    if (l != NULL) {
        l->iface.lpVtbl = (IEnumSpObjectTokensVtbl *)&g_list_vtbl;
        l->refs = 1;
        tv_objects(1);
    }
    return l;
}

static HRESULT STDMETHODCALLTYPE list_Next(IEnumSpObjectTokens *This, ULONG want, ISpObjectToken **out, ULONG *got)
{
    List *l = (List *)This;
    ULONG n = 0;

    if (out == NULL || (got == NULL && want != 1))
        return E_POINTER;
    while (n < want && l->at < l->n) {
        out[n] = l->tokens[l->at++];
        ISpObjectToken_AddRef(out[n]);
        n++;
    }
    if (got != NULL)
        *got = n;
    if (n == 0 && want > 0)
        out[0] = NULL;
    return n == want ? S_OK : S_FALSE;
}

static HRESULT STDMETHODCALLTYPE list_Skip(IEnumSpObjectTokens *This, ULONG n)
{
    List *l = (List *)This;

    if (n > l->n - l->at) {
        l->at = l->n;
        return S_FALSE;
    }
    l->at += n;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE list_Reset(IEnumSpObjectTokens *This)
{
    ((List *)This)->at = 0;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE list_Clone(IEnumSpObjectTokens *This, IEnumSpObjectTokens **out)
{
    List *l = (List *)This, *c;

    if (out == NULL)
        return E_POINTER;
    *out = NULL;
    c = list_new(l->n);
    if (c == NULL)
        return E_OUTOFMEMORY;
    for (c->n = 0; c->n < l->n; c->n++) {
        c->tokens[c->n] = l->tokens[c->n];
        ISpObjectToken_AddRef(c->tokens[c->n]);
    }
    c->at = l->at;
    *out = &c->iface;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE list_Item(IEnumSpObjectTokens *This, ULONG i, ISpObjectToken **out)
{
    List *l = (List *)This;

    if (out == NULL)
        return E_POINTER;
    *out = NULL;
    if (i >= l->n)
        return SPERR_NO_MORE_ITEMS;
    *out = l->tokens[i];
    ISpObjectToken_AddRef(*out);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE list_GetCount(IEnumSpObjectTokens *This, ULONG *n)
{
    if (n == NULL)
        return E_POINTER;
    *n = ((List *)This)->n;
    return S_OK;
}

static const IEnumSpObjectTokensVtbl g_list_vtbl = {
    list_QueryInterface, list_AddRef, list_Release,
    list_Next, list_Skip, list_Reset, list_Clone, list_Item, list_GetCount
};

HRESULT tv_voicelist_create(REFIID riid, void **ppv)
{
    int *numbers = (int *)malloc(TV_VOICES_MAX * sizeof *numbers), n, i;
    List *l;
    HRESULT hr;

    *ppv = NULL;
    if (numbers == NULL)
        return E_OUTOFMEMORY;
    n = tv_voices(numbers, TV_VOICES_MAX);
    l = list_new((ULONG)n);
    if (l == NULL) {
        free(numbers);
        return E_OUTOFMEMORY;
    }
    for (i = 0; i < n; i++) {
        TvCustom v;

        /* one that cannot be made is left out, and the others are still there */
        if (tv_voice_read(numbers[i], &v) && SUCCEEDED(make_token(&v, &l->tokens[l->n])))
            l->n++;
    }
    free(numbers);
    hr = list_QueryInterface(&l->iface, riid, ppv);
    list_Release(&l->iface);
    return hr;
}
