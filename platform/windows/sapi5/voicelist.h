/*
 * The voices that people have made, for SAPI to list with the others (voicelist.c).
 */
#ifndef TV_VOICELIST_H
#define TV_VOICELIST_H

#include <windows.h>
#include "sapi_ddk.h"

/* What a token says of a voice, whether the token is in the registry or not. */
typedef struct {
    WCHAR        label[192];    /* "OpenTV Peter (American English)" */
    const WCHAR *language;      /* "409" */
    const WCHAR *gender;
    const WCHAR *age;
} TvDescribed;

/* The value in a token that has the number of a voice somebody made, where a voice of the
 * library has its number in OpenTVVoice. */
#define TV_CUSTOM_VALUE  L"OpenTVCustom"
#define TV_VENDOR        L"OpenTV"

/* In tvsapi.c: a voice of the library, or one made from it and called `name`. */
void tv_describe(int voice, const WCHAR *name, TvDescribed *d);
int  tv_guid_eq(const GUID *a, const GUID *b);
/* So many more objects of ours for DllCanUnloadNow to wait for, or fewer. */
void tv_objects(LONG by);
extern const GUID CLSID_OpenTVEngine;

/* In voicelist.c. */
extern const GUID CLSID_OpenTVVoices;
HRESULT tv_voicelist_create(REFIID riid, void **ppv);

#endif
