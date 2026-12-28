/*
 * OpenTV Settings, gone through as a person would, and nothing of it seen or heard.
 *
 * config.c is in here whole, with the sound device and the two file dialogs replaced by
 * ones that remember.  It runs on a desktop of its own, which is never the one on the
 * screen, with a registry of its own in place of HKEY_CURRENT_USER (as in
 * sapi_real_test.c), so it can be run at any time.  A second thread presses the buttons.
 *
 * What a screen reader would say of each control is asked of Windows the way a screen
 * reader asks it, and printed, so that the names and the order can be read.
 *
 *   build\check\config_test.exe [a folder for pictures of the dialogs]
 */
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <commdlg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- what the program has instead of a sound device and file dialogs ------ */

static short *g_heard;
static size_t g_heard_n, g_heard_cap;
static DWORD g_heard_hz;
static WCHAR g_path[MAX_PATH * 2];      /* what the next file dialog answers */

static MMRESULT fake_open(LPHWAVEOUT out, UINT id, LPCWAVEFORMATEX f, DWORD_PTR e, DWORD_PTR u, DWORD how)
{
    (void)id; (void)e; (void)u; (void)how;
    *out = (HWAVEOUT)1;
    g_heard_n = 0;
    g_heard_hz = f->nSamplesPerSec;
    return MMSYSERR_NOERROR;
}

static MMRESULT fake_write(HWAVEOUT out, LPWAVEHDR h, UINT size)
{
    size_t n = h->dwBufferLength / 2;

    (void)out; (void)size;
    if (g_heard_n + n > g_heard_cap) {
        g_heard_cap = (g_heard_n + n) * 2;
        g_heard = (short *)realloc(g_heard, g_heard_cap * sizeof *g_heard);
    }
    memcpy(g_heard + g_heard_n, h->lpData, n * 2);
    g_heard_n += n;
    return MMSYSERR_NOERROR;
}

static MMRESULT fake_header(HWAVEOUT out, LPWAVEHDR h, UINT size)
{
    (void)out; (void)h; (void)size;
    return MMSYSERR_NOERROR;
}

static MMRESULT fake_out(HWAVEOUT out)
{
    (void)out;
    return MMSYSERR_NOERROR;
}

static WINBOOL fake_file(OPENFILENAMEW *o)
{
    wcscpy(o->lpstrFile, g_path);
    return g_path[0] != 0;
}

#undef GetSaveFileNameW
#undef GetOpenFileNameW
#define waveOutOpen fake_open
#define waveOutWrite fake_write
#define waveOutPrepareHeader fake_header
#define waveOutUnprepareHeader fake_header
#define waveOutReset fake_out
#define waveOutClose fake_out
#define GetSaveFileNameW fake_file
#define GetOpenFileNameW fake_file
#define wWinMain settings_main
#include "config.c"
#undef wWinMain

#include <initguid.h>
#include <oleacc.h>

/* -------------------------------------------------------------------------- */

static int g_fail, g_ran;
static HDESK g_desk;
static const WCHAR *g_pictures;

static void ok(int yes, const char *what)
{
    g_ran++;
    if (!yes)
        g_fail++;
    printf("%s %s\n", yes ? "ok  " : "FAIL", what);
    fflush(stdout);
}

/* A wide string to print, which printf will not do with every letter in one. */
static const char *u8(const WCHAR *w)
{
    static char out[4][1200];
    static int at;

    at = (at + 1) % 4;
    if (WideCharToMultiByte(CP_UTF8, 0, w, -1, out[at], sizeof out[at], NULL, NULL) == 0)
        out[at][0] = 0;
    return out[at];
}

/* ---- finding windows ----------------------------------------------------- */

typedef struct {
    const WCHAR *title;
    HWND found;
} Find;

static BOOL CALLBACK find_one(HWND h, LPARAM l)
{
    Find *f = (Find *)l;
    WCHAR t[200];

    GetWindowTextW(h, t, 200);
    if (IsWindowVisible(h) && IsWindowEnabled(h) && wcscmp(t, f->title) == 0)
        f->found = h;
    return f->found == NULL;
}

/* A window with this title that can be used, which a message box over it prevents. */
static HWND window(const WCHAR *title)
{
    Find f = { title, NULL };
    int i;

    for (i = 0; i < 400 && f.found == NULL; i++) {
        EnumDesktopWindows(g_desk, find_one, (LPARAM)&f);
        if (f.found == NULL)
            Sleep(10);
    }
    if (f.found == NULL)
        printf("     there is no window \"%s\"\n", u8(title));
    return f.found;
}

static void ok(int yes, const char *what);

/* A window is to go away.  With one that stays there is no going on. */
static void gone(HWND h)
{
    WCHAR t[200];
    int i;

    for (i = 0; i < 200 && IsWindow(h); i++)
        Sleep(10);
    if (IsWindow(h)) {
        GetWindowTextW(h, t, 200);
        printf("     \"%s\" does not close\n", u8(t));
        ok(0, "a window that is done with closes");
        ExitProcess(1);
    }
}

/* Until whatever has been posted has been dealt with. */
static void settle(HWND h)
{
    DWORD_PTR r;
    int i;

    for (i = 0; i < 3; i++) {
        SendMessageTimeoutW(h, WM_NULL, 0, 0, SMTO_NORMAL, 3000, &r);
        Sleep(15);
    }
}

static void press(HWND in, int id)
{
    PostMessageW(in, WM_COMMAND, MAKEWPARAM(id, BN_CLICKED), (LPARAM)GetDlgItem(in, id));
}

/* Another line of a box, and the program told as it is when a person does it. */
static void choose(HWND in, int id, int line)
{
    HWND box = GetDlgItem(in, id);

    SendMessageW(box, CB_SETCURSEL, (WPARAM)line, 0);
    SendMessageW(in, WM_COMMAND, MAKEWPARAM(id, CBN_SELCHANGE), (LPARAM)box);
}

static int line_of(HWND in, int id, const WCHAR *text)
{
    return (int)SendDlgItemMessageW(in, id, CB_FINDSTRINGEXACT, (WPARAM)-1, (LPARAM)text);
}

static HWND page_of(HWND sheet, int n)
{
    PropSheet_SetCurSel(sheet, NULL, n);
    settle(sheet);
    return PropSheet_GetCurrentPageHwnd(sheet);
}

static int list_is(HWND page, int line, const WCHAR *want)
{
    WCHAR got[600] = L"";
    LRESULT n = SendDlgItemMessageW(page, IDC_LIST, LB_GETCOUNT, 0, 0);

    if (line < n)
        SendDlgItemMessageW(page, IDC_LIST, LB_GETTEXT, (WPARAM)line, (LPARAM)got);
    if (wcscmp(got, want) != 0) {
        printf("     line %d of %d is \"%s\"\n", line, (int)n, u8(got));
        return 0;
    }
    return 1;
}

static int list_count(HWND page)
{
    return (int)SendDlgItemMessageW(page, IDC_LIST, LB_GETCOUNT, 0, 0);
}

static int list_at(HWND page)
{
    return (int)SendDlgItemMessageW(page, IDC_LIST, LB_GETCURSEL, 0, 0);
}

/* Answer a message box, whose text has this in it. */
static int answer(const WCHAR *with, int button)
{
    HWND h;
    WCHAR text[600] = L"";
    int i;

    for (i = 0; i < 300; i++) {
        h = window(TITLE);
        if (h != NULL && GetDlgItem(h, 0xffff) != NULL)
            break;
        Sleep(10);
    }
    if (h == NULL || GetDlgItem(h, 0xffff) == NULL)
        return 0;
    GetDlgItemTextW(h, 0xffff, text, 600);
    printf("     \"%s\"\n", u8(text));
    /* the button of a box that has only OK is numbered as Cancel is */
    press(h, GetDlgItem(h, button) != NULL ? button : IDCANCEL);
    gone(h);
    return wcsstr(text, with) != NULL;
}

/* ---- as a screen reader has it ------------------------------------------- */

/* The name and the role that Windows gives a control. */
static int spoken(HWND h, WCHAR *name, int cap, WCHAR *role)
{
    IAccessible *a = NULL;
    VARIANT self, r;
    BSTR s = NULL;

    name[0] = role[0] = 0;
    if (FAILED(AccessibleObjectFromWindow(h, (DWORD)OBJID_CLIENT, &IID_IAccessible, (void **)&a)))
        return 0;
    self.vt = VT_I4;
    self.lVal = CHILDID_SELF;
    if (SUCCEEDED(IAccessible_get_accName(a, self, &s)) && s != NULL) {
        wcsncpy(name, s, (size_t)cap - 1);
        name[cap - 1] = 0;
        SysFreeString(s);
    }
    if (SUCCEEDED(IAccessible_get_accRole(a, self, &r)) && r.vt == VT_I4)
        GetRoleTextW((DWORD)r.lVal, role, 60);
    IAccessible_Release(a);
    return name[0] != 0;
}

/* Go through a dialog with the Tab key: every control has a name, and no letter with Alt
 * is two of them. */
static int go_through(HWND dialog, int most)
{
    HWND first = GetNextDlgTabItem(dialog, NULL, FALSE), h = first;
    WCHAR name[200], role[60], letters[64] = L"";
    int n = 0, named = 1, twice = 0;

    if (h == NULL)
        return 0;
    do {
        WCHAR cls[60];

        /* the row of tabs has none, and each tab in it does */
        GetClassNameW(h, cls, 60);
        if (!spoken(h, name, 200, role) && lstrcmpiW(cls, WC_TABCONTROLW) != 0)
            named = 0;
        printf("     %2d. %s, %s\n", ++n, name[0] ? u8(name) : "(no name)", u8(role));
        h = GetNextDlgTabItem(dialog, h, FALSE);
    } while (h != NULL && h != first && n < most);
    for (h = GetWindow(dialog, GW_CHILD); h != NULL; h = GetWindow(h, GW_HWNDNEXT)) {
        WCHAR *amp, letter[2] = { 0, 0 };

        GetWindowTextW(h, name, 200);
        GetClassNameW(h, role, 60);
        amp = lstrcmpiW(role, L"Edit") == 0 ? NULL : wcschr(name, '&');
        if (amp == NULL || (GetWindowLongW(h, GWL_STYLE) & SS_NOPREFIX && role[0] == 'S'
                            && (GetWindowLongW(h, GWL_STYLE) & SS_NOPREFIX)))
            continue;
        letter[0] = amp[1];
        CharLowerW(letter);
        if (wcschr(letters, letter[0]) != NULL) {
            printf("     Alt+%s is there twice\n", u8(letter));
            twice = 1;
        }
        wcscat(letters, letter);
    }
    return named && !twice;
}

/* Nothing is cut off, or on top of something else. */
static int fits(HWND dialog)
{
    RECT all, a, b, over;
    HWND h, k;
    int fine = 1;
    WCHAR cls[60];

    GetClientRect(dialog, &all);
    for (h = GetWindow(dialog, GW_CHILD); h != NULL; h = GetWindow(h, GW_HWNDNEXT)) {
        if (!(GetWindowLongW(h, GWL_STYLE) & WS_VISIBLE))
            continue;
        GetWindowRect(h, &a);
        MapWindowPoints(NULL, dialog, (POINT *)&a, 2);
        if (a.left < 0 || a.top < 0 || a.right > all.right || a.bottom > all.bottom) {
            printf("     control %d is outside: %ld %ld %ld %ld in %ld %ld\n", GetDlgCtrlID(h),
                   a.left, a.top, a.right, a.bottom, all.right, all.bottom);
            fine = 0;
        }
        GetClassNameW(h, cls, 60);
        if (lstrcmpiW(cls, L"Static") == 0 || lstrcmpiW(cls, L"Button") == 0) {
            WCHAR text[300];
            HDC dc = GetDC(h);
            HGDIOBJ was = SelectObject(dc, (HGDIOBJ)SendMessageW(h, WM_GETFONT, 0, 0));
            RECT need = { 0, 0, a.right - a.left, 0 };

            GetWindowTextW(h, text, 300);
            DrawTextW(dc, text, -1, &need, DT_CALCRECT | DT_WORDBREAK);
            SelectObject(dc, was);
            ReleaseDC(h, dc);
            if ((GetWindowLongW(h, GWL_STYLE) & BS_TYPEMASK) != BS_GROUPBOX || cls[0] == 'S')
                if (need.right > a.right - a.left || need.bottom > a.bottom - a.top + 1) {
                    printf("     \"%s\" does not fit\n", u8(text));
                    fine = 0;
                }
        }
        for (k = GetWindow(h, GW_HWNDNEXT); k != NULL; k = GetWindow(k, GW_HWNDNEXT)) {
            WCHAR other[60];

            if (!(GetWindowLongW(k, GWL_STYLE) & WS_VISIBLE))
                continue;
            GetClassNameW(k, other, 60);
            if ((cls[0] == 'B' && (GetWindowLongW(h, GWL_STYLE) & BS_TYPEMASK) == BS_GROUPBOX)
                || (other[0] == 'B' && (GetWindowLongW(k, GWL_STYLE) & BS_TYPEMASK) == BS_GROUPBOX)
                || wcsncmp(other, L"msctls", 6) == 0 || wcsncmp(cls, L"msctls", 6) == 0)
                continue;
            GetWindowRect(k, &b);
            MapWindowPoints(NULL, dialog, (POINT *)&b, 2);
            if (IntersectRect(&over, &a, &b)) {
                printf("     controls %d and %d are on top of each other\n", GetDlgCtrlID(h),
                       GetDlgCtrlID(k));
                fine = 0;
            }
        }
    }
    return fine;
}

static void picture(HWND h, const WCHAR *name)
{
    WCHAR path[MAX_PATH];
    BITMAPFILEHEADER bf;
    BITMAPINFOHEADER bi;
    HDC dc, mem;
    HBITMAP bmp;
    void *bits;
    RECT r;
    FILE *f;

    if (g_pictures == NULL)
        return;
    settle(h);
    GetWindowRect(h, &r);
    memset(&bi, 0, sizeof bi);
    bi.biSize = sizeof bi;
    bi.biWidth = r.right - r.left;
    bi.biHeight = r.bottom - r.top;
    bi.biPlanes = 1;
    bi.biBitCount = 32;
    dc = GetDC(NULL);
    mem = CreateCompatibleDC(dc);
    bmp = CreateDIBSection(dc, (BITMAPINFO *)&bi, DIB_RGB_COLORS, &bits, NULL, 0);
    SelectObject(mem, bmp);
    PrintWindow(h, mem, 0);
    memset(&bf, 0, sizeof bf);
    bf.bfType = 0x4d42;
    bf.bfOffBits = sizeof bf + sizeof bi;
    bf.bfSize = bf.bfOffBits + (DWORD)(bi.biWidth * bi.biHeight * 4);
    wsprintfW(path, L"%s\\%s.bmp", g_pictures, name);
    f = _wfopen(path, L"wb");
    if (f != NULL) {
        fwrite(&bf, sizeof bf, 1, f);
        fwrite(&bi, sizeof bi, 1, f);
        fwrite(bits, 1, (size_t)(bi.biWidth * bi.biHeight * 4), f);
        fclose(f);
    }
    DeleteDC(mem);
    DeleteObject(bmp);
    ReleaseDC(NULL, dc);
}

/* ---- what was heard ------------------------------------------------------ */

typedef struct {
    short *p;
    size_t n, cap;
} Pcm;

static int TVTTS_CALL keep(const tvtts_event *ev, void *user)
{
    Pcm *b = (Pcm *)user;

    if (ev->type != TVTTS_AUDIO)
        return 0;
    if (b->n + ev->count > b->cap) {
        b->cap = (b->n + ev->count) * 2;
        b->p = (short *)realloc(b->p, b->cap * sizeof *b->p);
    }
    memcpy(b->p + b->n, ev->samples, ev->count * 2);
    b->n += ev->count;
    return 0;
}

/* Once it has stopped, whether what was heard is this voice saying this. */
static int heard(int voice, const WCHAR *text, uint32_t hz)
{
    tvtts_synth *s = tvtts_create(hz);
    Pcm b = { NULL, 0, 0 };
    size_t last = 0;
    int i, yes;

    for (i = 0; i < 200; i++) {
        Sleep(30);
        if (g_heard_n > 0 && g_heard_n == last)
            break;
        last = g_heard_n;
    }
    tvtts_set_voice(s, voice);
    tvtts_set_pitch(s, tvtts_voice_pitch(voice));
    tvtts_set_rate(s, tvtts_voice_rate(voice));
    tvtts_speak_utf16(s, (const uint16_t *)text, keep, &b);
    tvtts_destroy(s);
    yes = b.n > 1000 && b.n == g_heard_n && g_heard_hz == hz
        && memcmp(b.p, g_heard, b.n * 2) == 0;
    if (!yes)
        printf("     %u samples at %lu, and not %u at %lu\n", (unsigned)g_heard_n, g_heard_hz,
               (unsigned)b.n, (unsigned long)hz);
    free(b.p);
    g_heard_n = 0;
    return yes;
}

/* -------------------------------------------------------------------------- */

static int param(const char *key)
{
    int i;

    for (i = 0; i < tvtts_voice_param_count(); i++)
        if (strcmp(tvtts_voice_param(i)->key, key) == 0)
            return i;
    return 0;
}

static void type_into(HWND in, int id, const WCHAR *text)
{
    HWND h = GetDlgItem(in, id);

    SendMessageW(h, WM_SETTEXT, 0, (LPARAM)text);
    SendMessageW(in, WM_COMMAND, MAKEWPARAM(id, EN_KILLFOCUS), (LPARAM)h);
}

static int number_in(HWND in, const char *key)
{
    WCHAR t[20];

    GetDlgItemTextW(in, IDC_PARAM + param(key) * 2, t, 20);
    return _wtoi(t);
}

static void drive(void)
{
    HWND sheet = window(TITLE), page, d, list;
    WCHAR text[600], file[MAX_PATH];
    TvCustom v;
    TvDict words;
    int i, n, numbers[8];

    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    ok(sheet != NULL, "the window opens");
    if (sheet == NULL)
        return;

    /* --- the sample rate --- */
    page = page_of(sheet, 0);
    ok(go_through(sheet, 20), "every control of the first page has a name");
    ok(fits(page), "and all of it is to be seen");
    picture(sheet, L"1-general");
    ok(SendDlgItemMessageW(page, IDC_RATE, CB_GETCURSEL, 0, 0) == 1, "the rate is 11 kHz to begin with");
    choose(page, IDC_RATE, 4);
    ok(tv_settings_rate() == 4, "and another is kept as it is chosen");
    press(page, IDC_TEST);
    settle(sheet);
    ok(heard(0, preview_of("en"), 32000), "Test says something at that rate");
    choose(page, IDC_RATE, 1);

    /* --- voices --- */
    page = page_of(sheet, 1);
    list = GetDlgItem(page, IDC_LIST);
    ok(go_through(sheet, 20), "every control of the second page has a name");
    ok(fits(page), "and all of it is to be seen");
    picture(sheet, L"2-voices");
    ok(list_count(page) == 0 && !IsWindowEnabled(GetDlgItem(page, IDC_EDIT))
       && !IsWindowEnabled(GetDlgItem(page, IDC_DELETE)) && !IsWindowEnabled(GetDlgItem(page, IDC_EXPORT))
       && IsWindowEnabled(GetDlgItem(page, IDC_IMPORT)),
       "with no voices there is only New and Import");
    PostMessageW(list, WM_KEYDOWN, VK_RETURN, 0);
    d = window(L"New voice");
    ok(d != NULL, "Enter in the empty list makes a new voice");
    if (d == NULL)
        return;
    ok(go_through(d, 60), "every control of the editor has a name");
    ok(fits(d), "and all of it is to be seen");
    picture(d, L"3-voice");
    ok(SendDlgItemMessageW(d, IDC_BASE, CB_GETCOUNT, 0, 0) == tvtts_voice_count(),
       "the base can be any voice of the library");
    ok(number_in(d, "pitch") == tvtts_voice_pitch(0) && number_in(d, "head") == 100, "it begins as the first of them");
    press(d, IDOK);
    ok(answer(L"needs a name", IDOK), "a voice without a name is not kept");
    type_into(d, IDC_NAME, L"  My   \x201c" L"Big\" voice ");
    choose(d, IDC_BASE, line_of(d, IDC_BASE, L"Dieter (German)"));
    ok(number_in(d, "pitch") == tvtts_voice_pitch(17), "another base brings its own settings");
    type_into(d, IDC_PARAM + param("pitch") * 2, L"9999");
    type_into(d, IDC_PARAM + param("brightness") * 2, L"-40");
    type_into(d, IDC_PARAM + param("head") * 2, L"");
    ok(number_in(d, "pitch") == 500 && number_in(d, "brightness") == -40 && number_in(d, "head") == 60,
       "a number out of range is taken to the end of it");
    SendDlgItemMessageW(d, IDC_PARAM + param("head") * 2, WM_KEYDOWN, VK_UP, 0);
    ok(number_in(d, "head") == 61, "the arrow keys change one by one");
    type_into(d, IDC_PARAM + param("pitch") * 2, L"90");
    press(d, IDC_TEST);
    settle(d);
    v.like = 17;
    tv_voice_defaults(17, v.values);
    v.values[param("pitch")] = 90;
    v.values[param("brightness")] = -40;
    v.values[param("head")] = 61;
    n = tvtts_define_voice(3, 17, v.values, tvtts_voice_param_count());
    ok(heard(n, preview_of("de"), 11025), "Test is the voice as it stands, in its own language");
    press(d, IDOK);
    gone(d);
    settle(sheet);
    ok(list_count(page) == 1 && list_is(page, 0, L"My \x201c" L"Big\" voice (German)"), "OK puts it in the list");
    n = tv_voices(numbers, 8);
    memset(&v, 0, sizeof v);
    ok(n == 1 && tv_voice_read(numbers[0], &v) && v.like == 17 && v.values[param("pitch")] == 90
       && v.values[param("brightness")] == -40 && v.values[param("head")] == 61, "and keeps it");

    /* export, import */
    GetFullPathNameW(L"build\\check\\config_test.otv", MAX_PATH, file, NULL);
    DeleteFileW(file);
    wcscpy(g_path, file);
    press(page, IDC_EXPORT);
    settle(sheet);
    ok(GetFileAttributesW(file) != INVALID_FILE_ATTRIBUTES, "Export writes a file");
    press(page, IDC_IMPORT);
    settle(sheet);
    ok(list_count(page) == 2 && list_is(page, 1, L"My \x201c" L"Big\" voice (2) (German)") && list_at(page) == 1,
       "Import has it again under another name, and selects it");
    n = tv_voices(numbers, 8);
    {
        TvCustom o;

        ok(n == 2 && tv_voice_read(numbers[1], &o) && o.like == v.like
           && memcmp(o.values, v.values, sizeof v.values) == 0, "with the same settings");
    }
    {
        static const struct { const char *file; const WCHAR *said; } bad[] = {
            { "nonsense", L"not an OpenTV voice" },
            { "{\"format\":\"opentv-voice\",\"version\":2,\"name\":\"A\",\"base\":\"en:0\",\"settings\":{}}", L"newer version" },
            { "{\"format\":\"opentv-voice\",\"version\":1,\"name\":\"A\",\"base\":\"xx:0\",\"settings\":{}}", L"A is made from a voice" },
            { "{\"format\":\"opentv-voice\",\"version\":1,\"name\":\"A\",\"base\":\"en:0\",\"settings\":{\"head\":\"x\"}}", L"a number for head size" },
            { "{\"format\":\"opentv-voice\",\"version\":1,\"name\":\"\\u0007 \",\"base\":\"en:0\",\"settings\":{}}", L"needs a name" },
            { "{\"format\":\"opentv-voices\",\"version\":1}", L"not an OpenTV voice" },
        };

        for (i = 0; i < (int)(sizeof bad / sizeof *bad); i++) {
            FILE *f = _wfopen(file, L"wb");

            if (f == NULL)
                break;
            fputs(bad[i].file, f);
            fclose(f);
            press(page, IDC_IMPORT);
            ok(answer(bad[i].said, IDOK), "a file that is no good is refused, and it says why");
        }
        ok(tv_voices(numbers, 8) == 2, "and nothing came of any of them");
        DeleteFileW(file);
    }
    g_path[0] = 0;

    /* edit, with the name of the other one */
    PostMessageW(list, WM_KEYDOWN, VK_RETURN, 0);
    d = window(L"Edit voice");
    ok(d != NULL && number_in(d, "pitch") == 90 && number_in(d, "brightness") == -40, "Enter in the list edits what is selected");
    GetDlgItemTextW(d, IDC_BASE, text, 600);
    ok(wcscmp(text, L"Dieter (German)") == 0, "with its base");
    type_into(d, IDC_NAME, L"my \x201c" L"BIG\" voice");
    type_into(d, IDC_PARAM + param("pitch") * 2, L"120");
    press(d, IDOK);
    ok(answer(L"already.  Replace it?", IDNO) && IsWindow(d), "a name that is taken is asked about");
    press(d, IDOK);
    ok(answer(L"already.  Replace it?", IDYES), "and can be taken");
    gone(d);
    settle(sheet);
    n = tv_voices(numbers, 8);
    ok(n == 1 && list_count(page) == 1 && numbers[0] == 2 && tv_voice_read(2, &v)
       && v.values[param("pitch")] == 120, "which leaves the one that was edited");

    PostMessageW(list, WM_KEYDOWN, VK_DELETE, 0);
    ok(answer(L"Delete the voice", IDNO) && tv_voices(numbers, 8) == 1, "Delete asks first");
    press(page, IDC_DELETE);
    ok(answer(L"Delete the voice", IDYES), "and deletes");
    settle(sheet);
    ok(tv_voices(numbers, 8) == 0 && list_count(page) == 0
       && !IsWindowEnabled(GetDlgItem(page, IDC_DELETE)), "it is gone from the list too");

    /* --- the dictionary --- */
    page = page_of(sheet, 2);
    list = GetDlgItem(page, IDC_LIST);
    ok(go_through(sheet, 20), "every control of the third page has a name");
    ok(fits(page), "and all of it is to be seen");
    press(page, IDC_NEW);
    d = window(L"Add word");
    ok(d != NULL, "Add opens the editor");
    if (d == NULL)
        return;
    ok(!IsWindowEnabled(GetDlgItem(d, IDC_KIND)) && !IsWindowEnabled(GetDlgItem(d, IDC_PHONEMES)),
       "there are no phonemes for all languages");
    choose(d, IDC_LANGUAGE, line_of(d, IDC_LANGUAGE, L"American English"));
    ok(IsWindowEnabled(GetDlgItem(d, IDC_KIND)) && IsWindowEnabled(GetDlgItem(d, IDC_PHONEMES)),
       "but there are for English");
    ok(go_through(d, 20), "every control of the word editor has a name");
    ok(fits(d), "and all of it is to be seen");
    picture(d, L"5-word");
    press(d, IDOK);
    ok(answer(L"There is no word", IDOK), "it wants a word");
    type_into(d, IDC_WORD, L"tomato");
    press(d, IDC_TEST);
    ok(answer(L"nothing to say", IDOK), "and something to say");
    press(d, IDC_PHONEMES);
    settle(d);
    GetDlgItemTextW(d, IDC_SAY, text, 600);
    printf("     tomato is \"%s\"\n", u8(text));
    ok(wcsstr(text, L"T|MA1tO") != NULL && phonemes_chosen(d), "Show phonemes has what the voice says now");
    type_into(d, IDC_SAY, L"&T@M[1TO)");
    press(d, IDOK);
    ok(answer(L"not one of them", IDOK), "what is not a phoneme is refused");
    type_into(d, IDC_SAY, L"&T@Mo1TO");
    press(d, IDC_TEST);
    settle(d);
    ok(heard(0, L"\x1b[1I&T@Mo1TO\x1b[0I", 11025), "Test says the word that way");
    press(d, IDOK);
    gone(d);
    settle(sheet);
    ok(list_is(page, 0, L"tomato: phonemes &T@Mo1TO (American English)"), "OK puts it in the list");
    press(page, IDC_NEW);
    d = window(L"Add word");
    type_into(d, IDC_WORD, L"SQL");
    type_into(d, IDC_SAY, L"sequel");
    press(d, IDOK);
    gone(d);
    settle(sheet);
    ok(list_count(page) == 2 && list_is(page, 0, L"SQL: sequel (All languages)") && list_at(page) == 0,
       "a second, for every language");
    picture(sheet, L"4-dictionary");
    press(page, IDC_NEW);
    d = window(L"Add word");
    type_into(d, IDC_WORD, L"sql");
    type_into(d, IDC_SAY, L"squeal");
    press(d, IDOK);
    ok(answer(L"already.  Replace it?", IDYES), "a word that is there is asked about");
    gone(d);
    settle(sheet);
    ok(list_count(page) == 2 && list_is(page, 0, L"sql: squeal (All languages)"), "and replaced");
    press(page, IDC_NEW);
    d = window(L"Add word");
    type_into(d, IDC_WORD, L"SQL");
    type_into(d, IDC_SAY, L"S Q L");
    CheckDlgButton(d, IDC_CASE, BST_CHECKED);
    press(d, IDOK);
    gone(d);
    settle(sheet);
    ok(list_count(page) == 3, "but not one that is only for the same capitals");
    ok(tv_dict_load(&words) && words.n == 3, "all of them are kept");
    tv_dict_free(&words);

    /* edited into another that is there already */
    SendMessageW(list, LB_SETCURSEL, (WPARAM)SendMessageW(list, LB_FINDSTRING, (WPARAM)-1, (LPARAM)L"tomato"), 0);
    PostMessageW(list, WM_KEYDOWN, VK_RETURN, 0);
    d = window(L"Edit word");
    GetDlgItemTextW(d, IDC_SAY, text, 600);
    ok(d != NULL && phonemes_chosen(d) && wcscmp(text, L"&T@Mo1TO") == 0, "Enter edits a word");
    choose(d, IDC_LANGUAGE, 0);
    ok(!phonemes_chosen(d), "for all languages it is spelling again");
    type_into(d, IDC_WORD, L"SQL");
    type_into(d, IDC_SAY, L"database");
    press(d, IDOK);
    ok(answer(L"already.  Replace it?", IDYES), "one can take another's place");
    gone(d);
    settle(sheet);
    ok(list_count(page) == 2 && tv_dict_load(&words) && words.n == 2, "and then there is one fewer");
    tv_dict_free(&words);
    for (i = 2; i > 0; i--) {
        PostMessageW(list, WM_KEYDOWN, VK_DELETE, 0);
        ok(answer(L"from the dictionary?", IDYES), "Delete takes one out");
        settle(sheet);
        ok(list_count(page) == i - 1, "of the list");
    }
    ok(tv_dict_load(&words) && words.n == 0, "and in the end it is empty");
    tv_dict_free(&words);

    ok(!(GetWindowLongW(GetDlgItem(sheet, IDOK), GWL_STYLE) & WS_VISIBLE), "there is no OK, only Close");
    press(sheet, IDCANCEL);
    gone(sheet);
    ok(!IsWindow(sheet), "which closes it");
}

static DWORD WINAPI driver(LPVOID arg)
{
    (void)arg;
    SetThreadDesktop(g_desk);
    drive();
    printf("\n%d checks, %s\n", g_ran, g_fail ? "FAILED" : "all passed");
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), g_fail ? 1 : 0);
    return 0;
}

static DWORD WINAPI program(LPVOID arg)
{
    (void)arg;
    SetThreadDesktop(g_desk);
    settings_main(GetModuleHandleW(NULL), NULL, NULL, SW_SHOWNORMAL);
    Sleep(4000);                        /* the other thread ends the process */
    return 0;
}

int wmain(int argc, WCHAR **argv)
{
    WCHAR hive[MAX_PATH];
    HKEY all, machine;
    HANDLE t[2];

    g_pictures = argc > 1 ? argv[1] : NULL;
    GetFullPathNameW(L"build\\check\\config_test.hive", MAX_PATH, hive, NULL);
    DeleteFileW(hive);
    if (RegLoadAppKeyW(hive, &all, KEY_ALL_ACCESS, 0, 0) != ERROR_SUCCESS
        || RegCreateKeyExW(all, L"Machine", 0, NULL, 0, KEY_ALL_ACCESS, NULL, &machine, NULL)
        || RegOverridePredefKey(HKEY_CURRENT_USER, all) != ERROR_SUCCESS) {
        printf("no registry of our own to be had, so nothing was tried\n");
        return 2;
    }
    /* every language, whichever are installed here; it is asked for once */
    RegOverridePredefKey(HKEY_LOCAL_MACHINE, machine);
    language_here("en");
    RegOverridePredefKey(HKEY_LOCAL_MACHINE, NULL);
    g_desk = CreateDesktopW(L"OpenTVSettingsTest", NULL, NULL, 0, GENERIC_ALL, NULL);
    if (g_desk == NULL) {
        printf("no desktop of our own to be had, so nothing was tried\n");
        return 2;
    }
    t[0] = CreateThread(NULL, 0, program, NULL, 0, NULL);
    t[1] = CreateThread(NULL, 0, driver, NULL, 0, NULL);
    if (WaitForMultipleObjects(2, t, TRUE, 90000) == WAIT_TIMEOUT) {
        printf("\nFAIL it did not come to an end\n");
        fflush(stdout);
        TerminateProcess(GetCurrentProcess(), 1);
    }
    return g_fail ? 1 : 0;
}
