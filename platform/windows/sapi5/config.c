/*
 * OpenTV Settings: the sample rate, the voices and the dictionary of the SAPI voices.
 *
 * It is a property sheet of three pages.  What is changed is kept at once, as it is in
 * the NVDA add-on's voice manager, whose dialogs the voice page and the voice editor
 * are; so there is one button, Close.  settings.c keeps it all, for this user only, and
 * says what the server reads.
 *
 * Everything about the voices is asked of tvsapi.dll, which is next to this program:
 * what there is to set in one, how far, and how it sounds.  So nothing here knows one
 * setting from another, and a voice is heard as a program will have it.
 *
 * Every control is one of Windows' own and comes right after the text that names it.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <commdlg.h>
#include <mmsystem.h>
#include <prsht.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "config.h"
#include "settings.h"
#include "voicefile.h"

#define TITLE  L"OpenTV Settings"

static HINSTANCE g_inst;

/* ---- small helpers ------------------------------------------------------- */

static void wide(const char *s, WCHAR *out, int cap)
{
    if (s == NULL || MultiByteToWideChar(CP_UTF8, 0, s, -1, out, cap) == 0)
        out[0] = 0;
}

static int ask(HWND over, const WCHAR *what, UINT how)
{
    return MessageBoxW(over, what, TITLE, how);
}

static void complain(HWND over, const WCHAR *what)
{
    ask(over, what, MB_OK | MB_ICONERROR);
}

/* What could not be done, and why Windows says so. */
static void complain_error(HWND over, const WCHAR *what, LONG error)
{
    WCHAR all[400];

    wcscpy(all, what);
    wcscat(all, L"  ");
    FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL,
                   (DWORD)error, 0, all + wcslen(all), 300, NULL);
    complain(over, all);
}

/* Whether the two are one name, in capitals or not. */
static int same_name(const WCHAR *a, const WCHAR *b)
{
    WCHAR x[TV_NAME_MAX + 1], y[TV_NAME_MAX + 1];

    wcscpy(x, a);
    wcscpy(y, b);
    CharLowerW(x);
    CharLowerW(y);
    return wcscmp(x, y) == 0;
}

/* ---- the languages and their voices -------------------------------------- */

/* The languages the installer was told to install, or every one. */
static int language_here(const char *code)
{
    static WCHAR chosen[256];
    static int known;

    if (!known)
        known = tv_languages_chosen(HKEY_LOCAL_MACHINE, TV_USER_KEY, chosen, 256) ? 1 : 2;
    return known == 2 || tv_language_listed(chosen, code);
}

static int first_voice(const char *code)
{
    int i;

    for (i = 0; i < tvtts_voice_count(); i++)
        if (strcmp(tvtts_voice_language(i), code) == 0)
            return i;
    return 0;
}

static const char *first_language(void)
{
    int i;

    for (i = 0; i < tvtts_language_count(); i++)
        if (language_here(tvtts_language(i)))
            return tvtts_language(i);
    return tvtts_language(0);
}

/* "Peter (American English)" */
static void labelled(const WCHAR *name, int voice, WCHAR *out)
{
    WCHAR lang[96];

    wide(tvtts_language_name(tvtts_voice_language(voice)), lang, 96);
    wcscpy(out, name);
    wcscat(out, L" (");
    wcscat(out, lang);
    wcscat(out, L")");
}

/* The same sentences as the NVDA add-on says. */
static const WCHAR *preview_of(const char *code)
{
    static const struct {
        const char *code;
        const WCHAR *text;
    } k[] = {
        { "en", L"This is how your voice sounds. The quick brown fox jumps over the lazy dog." },
        { "de", L"So klingt Ihre Stimme. Zw\x00f6lf Boxk\x00e4mpfer jagen Viktor quer \x00fc" L"ber den Sylter Deich." },
        { "fr", L"Voici votre voix. Portez ce vieux whisky au juge blond qui fume." },
        { "es", L"As\x00ed suena su voz. El veloz murci\x00e9lago hind\x00fa com\x00ed" L"a feliz cardillo y kiwi." },
        { "it", L"Ecco la sua voce. Quel vituperabile xenofobo zelante assaggia il whisky ed esclama: alleluia!" },
        { "en-GB", L"This is how your voice sounds. The quick brown fox jumps over the lazy dog." },
        { "zh", L"\x8fd9\x662f\x60a8\x7684\x58f0\x97f3\x3002\x4eca\x5929\x5929\x6c14\x5f88\x597d\xff0c"
                L"\x6211\x4eec\x4e00\x8d77\x53bb\x516c\x56ed\x6563\x6b65\x5427\x3002" },
    };
    size_t i;

    for (i = 0; i < sizeof k / sizeof *k; i++)
        if (strcmp(k[i].code, code) == 0)
            return k[i].text;
    return k[0].text;
}

/* ---- being heard --------------------------------------------------------- */
/* One thing at a time, on a thread of its own, in blocks that the sound device gives
 * back as it plays them. */

#define BLOCKS   6
#define SAMPLES  2048

static struct {
    HANDLE thread, freed;
    volatile LONG stop;
    HWAVEOUT out;
    WAVEHDR head[BLOCKS];
    short block[BLOCKS][SAMPLES];
    int at, fill;
    tvtts_synth *synth;
    WCHAR *text;
} P;

/* Send the block that is full, and wait for the next to be free.  0 to go no further. */
static int next_block(void)
{
    WAVEHDR *h = &P.head[P.at];

    if (P.fill > 0) {
        h->dwBufferLength = (DWORD)(P.fill * sizeof(short));
        if (waveOutWrite(P.out, h, sizeof *h) != MMSYSERR_NOERROR)
            return 0;
        P.at = (P.at + 1) % BLOCKS;
        P.fill = 0;
    }
    while (P.head[P.at].dwFlags & WHDR_INQUEUE) {
        if (P.stop)
            return 0;
        WaitForSingleObject(P.freed, 50);
    }
    return !P.stop;
}

static int TVTTS_CALL on_event(const tvtts_event *ev, void *user)
{
    uint32_t i = 0;

    (void)user;
    if (ev->type != TVTTS_AUDIO)
        return P.stop != 0;
    while (i < ev->count) {
        uint32_t n = ev->count - i, room = SAMPLES - (uint32_t)P.fill;

        if (n > room)
            n = room;
        memcpy(&P.block[P.at][P.fill], ev->samples + i, n * sizeof(short));
        P.fill += (int)n;
        i += n;
        if (P.fill == SAMPLES && !next_block())
            return 1;
    }
    return P.stop != 0;
}

static DWORD WINAPI speaking(LPVOID arg)
{
    int i;

    (void)arg;
    tvtts_speak_utf16(P.synth, (const uint16_t *)P.text, on_event, NULL);
    next_block();
    for (i = 0; i < BLOCKS; i++)
        while (!P.stop && (P.head[i].dwFlags & WHDR_INQUEUE))
            WaitForSingleObject(P.freed, 50);
    return 0;
}

static void hush(void)
{
    int i;

    if (P.thread != NULL) {
        P.stop = 1;
        waveOutReset(P.out);
        WaitForSingleObject(P.thread, INFINITE);
        CloseHandle(P.thread);
        P.thread = NULL;
    }
    if (P.out != NULL) {
        waveOutReset(P.out);
        for (i = 0; i < BLOCKS; i++)
            waveOutUnprepareHeader(P.out, &P.head[i], sizeof P.head[i]);
        waveOutClose(P.out);
        P.out = NULL;
    }
    /* A synth that was stopped in the middle of some phonemes would go on reading them. */
    if (P.synth != NULL) {
        tvtts_destroy(P.synth);
        P.synth = NULL;
    }
    free(P.text);
    P.text = NULL;
}

/* Say something in a voice of the library's, or one it has been given the settings of,
 * at the sample rate that is chosen.  Whatever is being said stops, so hush() is first
 * for a caller that has a voice to give it. */
static void hear(HWND over, int voice, const WCHAR *text)
{
    WAVEFORMATEX f;
    int i, rate = tv_settings_rate();

    hush();
    P.synth = tvtts_create(tvtts_sample_rate_hz(rate));
    P.text = _wcsdup(text);
    if (P.freed == NULL)
        P.freed = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (P.synth == NULL || P.text == NULL || P.freed == NULL) {
        hush();
        return;
    }
    tvtts_set_voice(P.synth, voice);
    tvtts_set_pitch(P.synth, tvtts_voice_pitch(voice));
    tvtts_set_rate(P.synth, tvtts_voice_rate(voice));

    memset(&f, 0, sizeof f);
    f.wFormatTag = WAVE_FORMAT_PCM;
    f.nChannels = 1;
    f.nSamplesPerSec = tvtts_sample_rate_hz(rate);
    f.wBitsPerSample = 16;
    f.nBlockAlign = 2;
    f.nAvgBytesPerSec = f.nSamplesPerSec * 2;
    if (waveOutOpen(&P.out, WAVE_MAPPER, &f, (DWORD_PTR)P.freed, 0, CALLBACK_EVENT)
        != MMSYSERR_NOERROR) {
        P.out = NULL;
        hush();
        complain(over, L"The sound device could not be opened.");
        return;
    }
    memset(P.head, 0, sizeof P.head);
    for (i = 0; i < BLOCKS; i++) {
        P.head[i].lpData = (LPSTR)P.block[i];
        P.head[i].dwBufferLength = sizeof P.block[i];
        waveOutPrepareHeader(P.out, &P.head[i], sizeof P.head[i]);
    }
    P.at = P.fill = 0;
    P.stop = 0;
    P.thread = CreateThread(NULL, 0, speaking, NULL, 0, NULL);
}

/* ---- a page with a list -------------------------------------------------- */

/* In a list Enter edits what is selected and Delete deletes it, as well as the buttons. */
static LRESULT CALLBACK list_keys(HWND list, UINT m, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR ref)
{
    (void)id; (void)ref;
    if (m == WM_GETDLGCODE && l != 0 && ((MSG *)l)->message == WM_KEYDOWN
        && ((MSG *)l)->wParam == VK_RETURN)
        return DLGC_WANTMESSAGE;
    if (m == WM_KEYDOWN && (w == VK_RETURN || w == VK_DELETE)
        && GetKeyState(VK_CONTROL) >= 0 && GetKeyState(VK_SHIFT) >= 0) {
        HWND page = GetParent(list);
        int some = SendMessageW(list, LB_GETCURSEL, 0, 0) != LB_ERR;
        int which = w == VK_DELETE ? IDC_DELETE : some ? IDC_EDIT : IDC_NEW;

        if (some || w == VK_RETURN)
            PostMessageW(page, WM_COMMAND, MAKEWPARAM(which, BN_CLICKED),
                         (LPARAM)GetDlgItem(page, which));
        return 0;
    }
    if (m == WM_CHAR && w == '\r')
        return 0;
    if (m == WM_NCDESTROY)
        RemoveWindowSubclass(list, list_keys, 0);
    return DefSubclassProc(list, m, w, l);
}

static int selected(HWND page)
{
    LRESULT at = SendDlgItemMessageW(page, IDC_LIST, LB_GETCURSEL, 0, 0);

    return at == LB_ERR ? -1
                        : (int)SendDlgItemMessageW(page, IDC_LIST, LB_GETITEMDATA, (WPARAM)at, 0);
}

/* A list of lines, each with a number of its own, that is about to be sorted: by the
 * name each begins with, so that "Deep" is before "Deep (2)" whatever comes after it. */
typedef struct {
    WCHAR *text;
    int    name;            /* how much of it that is */
    int    data;
} Line;

static int by_line(const void *a, const void *b)
{
    const Line *x = (const Line *)a, *y = (const Line *)b;
    int way = CompareStringW(LOCALE_USER_DEFAULT, NORM_IGNORECASE | SORT_STRINGSORT,
                             x->text, x->name, y->text, y->name) - CSTR_EQUAL;

    return way != 0 ? way : x->data - y->data;
}

/* Fill the list, and select the line with this number; -1 for the first, and -2 - n for
 * the n-th, which is where the one before it was deleted. */
static void show(HWND page, Line *lines, int n, int select)
{
    static const int need_one[] = { IDC_EDIT, IDC_DELETE, IDC_EXPORT };
    HWND list = GetDlgItem(page, IDC_LIST);
    int i, at = select <= -2 ? -2 - select : 0, most = 0;
    HDC dc = GetDC(list);
    HGDIOBJ was = SelectObject(dc, (HGDIOBJ)SendMessageW(list, WM_GETFONT, 0, 0));
    SIZE size;

    qsort(lines, (size_t)n, sizeof *lines, by_line);
    SendMessageW(list, WM_SETREDRAW, FALSE, 0);
    SendMessageW(list, LB_RESETCONTENT, 0, 0);
    for (i = 0; i < n; i++) {
        SendMessageW(list, LB_ADDSTRING, 0, (LPARAM)lines[i].text);
        SendMessageW(list, LB_SETITEMDATA, (WPARAM)i, lines[i].data);
        if (select >= 0 && lines[i].data == select)
            at = i;
        if (GetTextExtentPoint32W(dc, lines[i].text, (int)wcslen(lines[i].text), &size)
            && size.cx > most)
            most = size.cx;
        free(lines[i].text);
    }
    free(lines);
    SelectObject(dc, was);
    ReleaseDC(list, dc);
    SendMessageW(list, LB_SETHORIZONTALEXTENT, (WPARAM)most + 8, 0);
    if (n > 0)
        SendMessageW(list, LB_SETCURSEL, (WPARAM)(at < n ? at : n - 1), 0);
    SendMessageW(list, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(list, NULL, TRUE);
    for (i = 0; i < 3; i++)
        if (GetDlgItem(page, need_one[i]) != NULL)
            EnableWindow(GetDlgItem(page, need_one[i]), n > 0);
}

static void focus_list(HWND page)
{
    SetFocus(GetDlgItem(page, IDC_LIST));
}

/* ---- the first page: the sample rate ------------------------------------- */

static INT_PTR CALLBACK general_page(HWND page, UINT m, WPARAM w, LPARAM l)
{
    static const WCHAR *const names[TV_RATES] = {
        L"8 kHz", L"11 kHz", L"16 kHz", L"22 kHz", L"32 kHz", L"44.1 kHz", L"48 kHz"
    };
    HWND rate = GetDlgItem(page, IDC_RATE);
    LONG error;
    int i;

    (void)l;
    switch (m) {
    case WM_INITDIALOG:
        for (i = 0; i < TV_RATES; i++)
            ComboBox_AddString(rate, names[i]);
        ComboBox_SetCurSel(rate, tv_settings_rate());
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(w) == IDC_RATE && HIWORD(w) == CBN_SELCHANGE) {
            error = tv_settings_put_rate(ComboBox_GetCurSel(rate));
            if (error != ERROR_SUCCESS)
                complain_error(page, L"The sample rate could not be saved.", error);
        } else if (LOWORD(w) == IDC_TEST) {
            hear(page, first_voice(first_language()), preview_of(first_language()));
        }
        return TRUE;
    }
    return FALSE;
}

/* ---- the voice editor ---------------------------------------------------- */

/* The custom voice with a name, or 0. */
static int voice_called(const WCHAR *name)
{
    static int numbers[TV_VOICES_MAX];
    int n = tv_voices(numbers, TV_VOICES_MAX), i;
    TvCustom v;

    for (i = 0; i < n; i++)
        if (tv_voice_read(numbers[i], &v) && same_name(v.name, name))
            return v.number;
    return 0;
}

static int spin_of(HWND dialog, int param)
{
    const tvtts_voice_param_info *p = tvtts_voice_param(param);
    WCHAR text[16];
    long v;

    GetDlgItemTextW(dialog, IDC_PARAM + param * 2, text, 16);
    v = wcstol(text, NULL, 10);
    return (int)(v < p->min ? p->min : v > p->max ? p->max : v);
}

static void set_spins(HWND dialog, const int32_t *values)
{
    int i;

    for (i = 0; i < tvtts_voice_param_count(); i++)
        SendDlgItemMessageW(dialog, IDC_PARAM + i * 2 + 1, UDM_SETPOS32, 0, values[i]);
}

static HWND control(HWND dialog, const WCHAR *what, const WCHAR *text, DWORD style, DWORD ex,
                    RECT r, int id)
{
    HWND h;

    MapDialogRect(dialog, &r);
    h = CreateWindowExW(ex, what, text, WS_CHILD | WS_VISIBLE | style, r.left, r.top,
                        r.right - r.left, r.bottom - r.top, dialog, (HMENU)(INT_PTR)id, g_inst, NULL);
    SendMessageW(h, WM_SETFONT, (WPARAM)SendMessageW(dialog, WM_GETFONT, 0, 0), FALSE);
    return h;
}

static RECT box(int x, int y, int cx, int cy)
{
    RECT r = { x, y, x + cx, y + cy };

    return r;
}

/* In dialog units: a column of settings, a line of one, and what is around a group. */
#define COLUMN  196
#define LINE    15
#define ABOVE   11
#define BELOW   5
#define TOP     44

/*
 * The settings, group by group as the library has them: down one column until half of
 * them are in it, and then down another, so that the Tab key goes the way the eye does.
 * Each is an edit field with the arrows that Windows has for one.
 */
static void make_settings(HWND dialog)
{
    static const int buttons[] = { IDC_TEST, IDOK, IDCANCEL };
    int n = tvtts_voice_param_count(), i, j, k, column, bottom[2] = { TOP, TOP }, low, x, y;
    WCHAR name[64], text[96], number[16];
    RECT r, all;

    for (i = 0; i < n; i = j) {
        const char *group = tvtts_voice_param(i)->group;

        for (j = i; j < n && strcmp(tvtts_voice_param(j)->group, group) == 0; j++)
            ;
        column = i * 2 >= n;
        x = 7 + column * (COLUMN + 6);
        y = bottom[column];
        wide(group, name, 64);
        control(dialog, L"BUTTON", name, BS_GROUPBOX, 0,
                box(x, y, COLUMN, ABOVE + (j - i) * LINE + BELOW), -1);
        y += ABOVE;
        for (k = i; k < j; k++, y += LINE) {
            const tvtts_voice_param_info *p = tvtts_voice_param(k);
            HWND edit, spin;

            /* "Head size (60 to 150%):" */
            wide(p->name, name, 64);
            wcscpy(text, name);
            wcscat(text, L" (");
            _itow(p->min, number, 10);
            wcscat(text, number);
            wcscat(text, L" to ");
            _itow(p->max, number, 10);
            wcscat(text, number);
            if (p->unit[0] && p->unit[0] != '%')
                wcscat(text, L" ");
            wide(p->unit, number, 16);
            wcscat(text, number);
            wcscat(text, L"):");
            control(dialog, L"STATIC", text, SS_LEFT | SS_NOPREFIX, 0, box(x + 6, y + 2, 138, 9), -1);
            edit = control(dialog, L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE,
                           box(x + 146, y, 44, 12), IDC_PARAM + k * 2);
            SendMessageW(edit, EM_LIMITTEXT, 6, 0);
            spin = control(dialog, UPDOWN_CLASSW, L"",
                           UDS_SETBUDDYINT | UDS_ALIGNRIGHT | UDS_ARROWKEYS | UDS_NOTHOUSANDS, 0,
                           box(0, 0, 0, 0), IDC_PARAM + k * 2 + 1);
            SendMessageW(spin, UDM_SETBUDDY, (WPARAM)edit, 0);
            SendMessageW(spin, UDM_SETRANGE32, (WPARAM)p->min, p->max);
        }
        bottom[column] = y + BELOW + 4;
    }
    low = bottom[0] > bottom[1] ? bottom[0] : bottom[1];

    /* The buttons go below, and after them in the order of the Tab key. */
    for (i = 0; i < 3; i++) {
        HWND h = GetDlgItem(dialog, buttons[i]);

        GetWindowRect(h, &r);
        MapWindowPoints(NULL, dialog, (POINT *)&r, 2);
        all = box(0, low + 3, 0, 14);
        MapDialogRect(dialog, &all);
        SetWindowPos(h, HWND_BOTTOM, r.left, all.top, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
    }
    all = box(0, 0, 7 + COLUMN + 6 + COLUMN + 7, low + 24);
    MapDialogRect(dialog, &all);
    AdjustWindowRectEx(&all, (DWORD)GetWindowLongW(dialog, GWL_STYLE), FALSE,
                       (DWORD)GetWindowLongW(dialog, GWL_EXSTYLE));
    SetWindowPos(dialog, NULL, 0, 0, all.right - all.left, all.bottom - all.top,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

/* Over the window it was opened from, and all of it on the screen. */
static void centre(HWND dialog)
{
    HWND over = GetParent(dialog);
    MONITORINFO on;
    RECT r, o;
    int x, y;

    on.cbSize = sizeof on;
    GetWindowRect(dialog, &r);
    GetWindowRect(over, &o);
    GetMonitorInfoW(MonitorFromWindow(over, MONITOR_DEFAULTTONEAREST), &on);
    x = (o.left + o.right - (r.right - r.left)) / 2;
    y = (o.top + o.bottom - (r.bottom - r.top)) / 2;
    if (x + r.right - r.left > on.rcWork.right)
        x = on.rcWork.right - (r.right - r.left);
    if (y + r.bottom - r.top > on.rcWork.bottom)
        y = on.rcWork.bottom - (r.bottom - r.top);
    if (x < on.rcWork.left)
        x = on.rcWork.left;
    if (y < on.rcWork.top)
        y = on.rcWork.top;
    SetWindowPos(dialog, NULL, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

static void take_voice(HWND dialog, TvCustom *v)
{
    HWND base = GetDlgItem(dialog, IDC_BASE);
    int i;

    v->like = (int)ComboBox_GetItemData(base, ComboBox_GetCurSel(base));
    for (i = 0; i < tvtts_voice_param_count() && i < TV_VALUES_MAX; i++)
        v->values[i] = spin_of(dialog, i);
}

static INT_PTR CALLBACK voice_editor(HWND dialog, UINT m, WPARAM w, LPARAM l)
{
    TvCustom *v = (TvCustom *)GetWindowLongPtrW(dialog, DWLP_USER);
    HWND base = GetDlgItem(dialog, IDC_BASE);
    WCHAR name[TV_NAME_MAX * 2], label[256];
    LONG error;
    int i, at, other;

    switch (m) {
    case WM_INITDIALOG:
        v = (TvCustom *)l;
        SetWindowLongPtrW(dialog, DWLP_USER, l);
        SetWindowTextW(dialog, v->number > 0 ? L"Edit voice" : L"New voice");
        SendDlgItemMessageW(dialog, IDC_NAME, EM_LIMITTEXT, TV_NAME_MAX, 0);
        SetDlgItemTextW(dialog, IDC_NAME, v->name);
        for (i = 0; i < tvtts_voice_count(); i++) {
            /* one whose language is not installed can still be what a voice is made from */
            if (!language_here(tvtts_voice_language(i)) && i != v->like)
                continue;
            wide(tvtts_voice_name(i), name, TV_NAME_MAX);
            labelled(name, i, label);
            at = ComboBox_AddString(base, label);
            ComboBox_SetItemData(base, at, i);
            if (i == v->like)
                ComboBox_SetCurSel(base, at);
        }
        make_settings(dialog);
        set_spins(dialog, v->values);
        centre(dialog);
        return TRUE;

    case WM_COMMAND:
        if (LOWORD(w) >= IDC_PARAM && HIWORD(w) == EN_KILLFOCUS) {
            /* a number out of range, or none, becomes the nearest there is */
            i = (LOWORD(w) - IDC_PARAM) / 2;
            SendDlgItemMessageW(dialog, IDC_PARAM + i * 2 + 1, UDM_SETPOS32, 0, spin_of(dialog, i));
            return TRUE;
        }
        switch (LOWORD(w)) {
        case IDC_BASE:
            if (HIWORD(w) == CBN_SELCHANGE) {
                /* another voice to start from is a fresh start */
                int32_t values[TV_VALUES_MAX];

                tv_voice_defaults((int)ComboBox_GetItemData(base, ComboBox_GetCurSel(base)), values);
                set_spins(dialog, values);
            }
            return TRUE;
        case IDC_TEST: {
            TvCustom t;

            take_voice(dialog, &t);
            hush();
            i = tvtts_define_voice(0, t.like, t.values, tvtts_voice_param_count());
            if (i > 0)
                hear(dialog, i, preview_of(tvtts_voice_language(t.like)));
            return TRUE;
        }
        case IDOK:
            GetDlgItemTextW(dialog, IDC_NAME, name, TV_NAME_MAX * 2);
            if (!tv_clean_name(name, label)) {
                complain(dialog, L"The voice needs a name.");
                SetFocus(GetDlgItem(dialog, IDC_NAME));
                return TRUE;
            }
            other = voice_called(label);
            if (other != 0 && other != v->number) {
                TvCustom o;
                WCHAR what[TV_NAME_MAX + 80];

                tv_voice_read(other, &o);
                wcscpy(what, L"There is a voice called ");
                wcscat(what, o.name);
                wcscat(what, L" already.  Replace it?");
                if (ask(dialog, what, MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) != IDYES) {
                    SetFocus(GetDlgItem(dialog, IDC_NAME));
                    return TRUE;
                }
                if (v->number <= 0) {
                    v->number = other;
                    other = 0;
                }
            } else {
                other = 0;
            }
            wcscpy(v->name, label);
            take_voice(dialog, v);
            error = tv_voice_write(v);
            if (error == ERROR_SUCCESS && other != 0)
                error = tv_voice_delete(other);
            if (error != ERROR_SUCCESS) {
                complain_error(dialog, L"The voice could not be saved.", error);
                return TRUE;
            }
            hush();
            EndDialog(dialog, IDOK);
            return TRUE;
        case IDCANCEL:
            hush();
            EndDialog(dialog, IDCANCEL);
            return TRUE;
        }
        break;
    }
    return FALSE;
}

/* ---- the second page: voices --------------------------------------------- */

static void show_voices(HWND page, int select)
{
    static int numbers[TV_VOICES_MAX];
    int n = tv_voices(numbers, TV_VOICES_MAX), i, kept = 0;
    Line *lines = (Line *)malloc((size_t)(n + 1) * sizeof *lines);
    WCHAR label[256];
    TvCustom v;

    if (lines == NULL)
        return;
    for (i = 0; i < n; i++) {
        if (!tv_voice_read(numbers[i], &v))
            continue;
        labelled(v.name, v.like, label);
        lines[kept].text = _wcsdup(label);
        lines[kept].name = (int)wcslen(v.name);
        lines[kept].data = v.number;
        kept += lines[kept].text != NULL;
    }
    show(page, lines, kept, select);
}

static int voice_path(HWND page, WCHAR *path, const WCHAR *title, int save)
{
    OPENFILENAMEW o;

    memset(&o, 0, sizeof o);
    o.lStructSize = sizeof o;
    o.hwndOwner = page;
    o.lpstrFilter = L"OpenTV voice (*.otv)\0*.otv\0";
    o.lpstrFile = path;
    o.nMaxFile = MAX_PATH * 2;
    o.lpstrTitle = title;
    o.lpstrDefExt = L"otv";
    o.Flags = OFN_EXPLORER | OFN_HIDEREADONLY | OFN_NOCHANGEDIR
        | (save ? OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST : OFN_FILEMUSTEXIST);
    return save ? GetSaveFileNameW(&o) : GetOpenFileNameW(&o);
}

static void export_voice(HWND page, const TvCustom *v)
{
    WCHAR path[MAX_PATH * 2];
    DWORD error;
    int i;

    /* a name can have in it what a file's cannot */
    wcscpy(path, v->name);
    for (i = 0; path[i]; i++)
        if (wcschr(L"<>:\"/\\|?*", path[i]) != NULL)
            path[i] = '_';
    wcscat(path, L".otv");
    if (!voice_path(page, path, L"Export voice", 1))
        return;
    error = tv_file_write(path, v);
    if (error != ERROR_SUCCESS)
        complain_error(page, L"The voice could not be exported.", (LONG)error);
}

/* Keep a voice that somebody sent, under a name nothing else has.  Its number, or 0. */
static int import_voice(HWND page)
{
    WCHAR path[MAX_PATH * 2] = L"", why[TV_WHY], first[TV_NAME_MAX + 1], number[16];
    TvCustom v;
    LONG error;
    int n;

    if (!voice_path(page, path, L"Import voice", 0))
        return 0;
    if (!tv_file_read(path, &v, why)) {
        complain(page, why);
        return 0;
    }
    wcscpy(first, v.name);
    first[TV_NAME_MAX - 6] = 0;
    for (n = 2; voice_called(v.name) != 0; n++) {
        _itow(n, number, 10);
        wcscpy(v.name, first);
        wcscat(v.name, L" (");
        wcscat(v.name, number);
        wcscat(v.name, L")");
    }
    error = tv_voice_write(&v);
    if (error != ERROR_SUCCESS) {
        complain_error(page, L"The voice could not be saved.", error);
        return 0;
    }
    return v.number;
}

static INT_PTR CALLBACK voices_page(HWND page, UINT m, WPARAM w, LPARAM l)
{
    WCHAR what[TV_NAME_MAX + 40];
    TvCustom v;
    LONG error;
    int number, at;

    (void)l;
    switch (m) {
    case WM_INITDIALOG:
        SetWindowSubclass(GetDlgItem(page, IDC_LIST), list_keys, 0, 0);
        show_voices(page, -1);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(w) == IDC_LIST && HIWORD(w) == LBN_DBLCLK)
            w = IDC_EDIT;
        else if (HIWORD(w) != BN_CLICKED)
            return FALSE;
        number = selected(page);
        switch (LOWORD(w)) {
        case IDC_NEW:
            memset(&v, 0, sizeof v);
            v.like = first_voice(first_language());
            tv_voice_defaults(v.like, v.values);
            if (DialogBoxParamW(g_inst, MAKEINTRESOURCEW(IDD_VOICE), GetParent(page), voice_editor,
                                (LPARAM)&v) == IDOK)
                show_voices(page, v.number);
            focus_list(page);
            return TRUE;
        case IDC_EDIT:
            if (number > 0 && tv_voice_read(number, &v)
                && DialogBoxParamW(g_inst, MAKEINTRESOURCEW(IDD_VOICE), GetParent(page),
                                   voice_editor, (LPARAM)&v) == IDOK)
                show_voices(page, v.number);
            focus_list(page);
            return TRUE;
        case IDC_DELETE:
            if (number <= 0 || !tv_voice_read(number, &v))
                return TRUE;
            wcscpy(what, L"Delete the voice ");
            wcscat(what, v.name);
            wcscat(what, L"?");
            if (ask(page, what, MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) == IDYES) {
                at = (int)SendDlgItemMessageW(page, IDC_LIST, LB_GETCURSEL, 0, 0);
                error = tv_voice_delete(number);
                if (error != ERROR_SUCCESS)
                    complain_error(page, L"The voice could not be deleted.", error);
                show_voices(page, -2 - at);
            }
            focus_list(page);
            return TRUE;
        case IDC_EXPORT:
            if (number > 0 && tv_voice_read(number, &v))
                export_voice(page, &v);
            return TRUE;
        case IDC_IMPORT:
            number = import_voice(page);
            if (number > 0) {
                show_voices(page, number);
                focus_list(page);
            }
            return TRUE;
        }
        break;
    }
    return FALSE;
}

/* ---- a word of the dictionary -------------------------------------------- */

typedef struct {
    TvDict *d;
    int     at;         /* which one it is, or -1 for a new one */
} Editing;

static void language_of(HWND dialog, char *out)
{
    HWND list = GetDlgItem(dialog, IDC_LANGUAGE);
    int i = (int)ComboBox_GetItemData(list, ComboBox_GetCurSel(list));

    strcpy(out, i < 0 ? "*" : tvtts_language(i));
}

static int phonemes_chosen(HWND dialog)
{
    return ComboBox_GetCurSel(GetDlgItem(dialog, IDC_KIND)) == 1;
}

/* Only the two Englishes can be told how to say something in phonemes. */
static void language_chosen(HWND dialog)
{
    char code[12];
    int can;

    language_of(dialog, code);
    can = tv_phonemes_in(code);
    if (!can)
        ComboBox_SetCurSel(GetDlgItem(dialog, IDC_KIND), 0);
    EnableWindow(GetDlgItem(dialog, IDC_KIND), can);
    EnableWindow(GetDlgItem(dialog, IDC_PHONEMES), can);
}

/* What the dialog says, as a dictionary of one word.  0 with something missing, which the
 * person has been told. */
static int take_word(HWND dialog, TvDict *one)
{
    WCHAR word[TV_WORD_MAX + 1], say[TV_SAY_MAX + 1];
    char code[12];
    unsigned flags = phonemes_chosen(dialog) ? TV_W_PHONEMES : 0;
    int missing = 0;

    memset(one, 0, sizeof *one);
    GetDlgItemTextW(dialog, IDC_WORD, word, TV_WORD_MAX + 1);
    GetDlgItemTextW(dialog, IDC_SAY, say, TV_SAY_MAX + 1);
    language_of(dialog, code);
    if (IsDlgButtonChecked(dialog, IDC_CASE) == BST_CHECKED)
        flags |= TV_W_CASE;
    if (wcsspn(word, L" \t\xa0") == wcslen(word))
        missing = IDC_WORD;
    else if (wcsspn(say, L" \t\xa0") == wcslen(say))
        missing = IDC_SAY;
    if (missing) {
        complain(dialog, missing == IDC_WORD ? L"There is no word."
                                             : L"There is nothing to say the word as.");
        SetFocus(GetDlgItem(dialog, missing));
        return 0;
    }
    if ((flags & TV_W_PHONEMES) && !tv_phonemes_ok(say)) {
        complain(dialog, L"There is a character in the phonemes that is not one of them.");
        SetFocus(GetDlgItem(dialog, IDC_SAY));
        return 0;
    }
    if (tv_dict_put(one, -1, code, flags, word, say) < 0) {
        complain(dialog, L"The word could not be used.");
        return 0;
    }
    return 1;
}

static void test_word(HWND dialog)
{
    TvDict one;
    const char *code;
    WCHAR *text;
    ULONG n = 0;
    int phonemes = 0;

    if (!take_word(dialog, &one))
        return;
    code = one.w[0].lang[0] == '*' ? first_language() : one.w[0].lang;
    text = tv_dict_apply(&one, code, one.w[0].word, (ULONG)wcslen(one.w[0].word), &n, &phonemes);
    if (text != NULL)
        hear(dialog, first_voice(code), text);
    free(text);
    tv_dict_free(&one);
}

/* Put what the voice says now into the field, to begin from. */
static void show_phonemes(HWND dialog)
{
    WCHAR text[TV_SAY_MAX + 1];
    char code[12], utf8[TV_SAY_MAX * 3 + 1], got[1024];
    tvtts_synth *s;
    int n;

    GetDlgItemTextW(dialog, IDC_SAY, text, TV_SAY_MAX + 1);
    if (phonemes_chosen(dialog) || wcsspn(text, L" \t") == wcslen(text))
        GetDlgItemTextW(dialog, IDC_WORD, text, TV_SAY_MAX + 1);
    if (wcsspn(text, L" \t") == wcslen(text)) {
        complain(dialog, L"There is no word.");
        SetFocus(GetDlgItem(dialog, IDC_WORD));
        return;
    }
    language_of(dialog, code);
    WideCharToMultiByte(CP_UTF8, 0, text, -1, utf8, sizeof utf8, NULL, NULL);
    s = tvtts_create(11025);
    if (s == NULL)
        return;
    tvtts_set_voice(s, first_voice(code));
    got[0] = 0;
    n = tvtts_text_to_phonemes(s, utf8, got, sizeof got);
    tvtts_destroy(s);
    if (n <= 1 || n > (int)sizeof got)
        return;
    /* the end of the sentence is not a part of the word */
    n = (int)strlen(got);
    while (n > 0 && (got[n - 1] == '.' || got[n - 1] == ' '))
        got[--n] = 0;
    wide(got, text, TV_SAY_MAX + 1);
    ComboBox_SetCurSel(GetDlgItem(dialog, IDC_KIND), 1);
    SetDlgItemTextW(dialog, IDC_SAY, text);
    SendDlgItemMessageW(dialog, IDC_SAY, EM_SETSEL, 0, -1);
    SetFocus(GetDlgItem(dialog, IDC_SAY));
}

static INT_PTR CALLBACK word_editor(HWND dialog, UINT m, WPARAM w, LPARAM l)
{
    Editing *e = (Editing *)GetWindowLongPtrW(dialog, DWLP_USER);
    HWND list = GetDlgItem(dialog, IDC_LANGUAGE), kind = GetDlgItem(dialog, IDC_KIND);
    const TvWord *x;
    WCHAR name[96];
    TvDict one;
    LONG error;
    int i, at;

    switch (m) {
    case WM_INITDIALOG:
        e = (Editing *)l;
        SetWindowLongPtrW(dialog, DWLP_USER, l);
        x = e->at >= 0 ? &e->d->w[e->at] : NULL;
        SetWindowTextW(dialog, x != NULL ? L"Edit word" : L"Add word");
        SendDlgItemMessageW(dialog, IDC_WORD, EM_LIMITTEXT, TV_WORD_MAX, 0);
        SendDlgItemMessageW(dialog, IDC_SAY, EM_LIMITTEXT, TV_SAY_MAX, 0);
        at = ComboBox_AddString(list, L"All languages");
        ComboBox_SetItemData(list, at, -1);
        ComboBox_SetCurSel(list, at);
        for (i = 0; i < tvtts_language_count(); i++) {
            int its = x != NULL && strcmp(x->lang, tvtts_language(i)) == 0;

            if (!language_here(tvtts_language(i)) && !its)
                continue;
            wide(tvtts_language_name(tvtts_language(i)), name, 96);
            at = ComboBox_AddString(list, name);
            ComboBox_SetItemData(list, at, i);
            if (its)
                ComboBox_SetCurSel(list, at);
        }
        ComboBox_AddString(kind, L"Ordinary spelling");
        ComboBox_AddString(kind, L"Phonemes");
        ComboBox_SetCurSel(kind, x != NULL && (x->flags & TV_W_PHONEMES) ? 1 : 0);
        if (x != NULL) {
            SetDlgItemTextW(dialog, IDC_WORD, x->word);
            SetDlgItemTextW(dialog, IDC_SAY, x->say);
            CheckDlgButton(dialog, IDC_CASE, x->flags & TV_W_CASE ? BST_CHECKED : BST_UNCHECKED);
        }
        language_chosen(dialog);
        centre(dialog);
        return TRUE;

    case WM_COMMAND:
        switch (LOWORD(w)) {
        case IDC_LANGUAGE:
            if (HIWORD(w) == CBN_SELCHANGE)
                language_chosen(dialog);
            return TRUE;
        case IDC_TEST:
            test_word(dialog);
            return TRUE;
        case IDC_PHONEMES:
            show_phonemes(dialog);
            return TRUE;
        case IDOK:
            if (!take_word(dialog, &one))
                return TRUE;
            x = &one.w[0];
            i = tv_dict_find(e->d, x->lang, x->flags, x->word);
            if (i >= 0 && i != e->at) {
                WCHAR what[TV_WORD_MAX + 80];

                wcscpy(what, L"The dictionary has ");
                wcscat(what, x->word);
                wcscat(what, L" already.  Replace it?");
                if (ask(dialog, what, MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) != IDYES) {
                    tv_dict_free(&one);
                    SetFocus(GetDlgItem(dialog, IDC_WORD));
                    return TRUE;
                }
            }
            at = tv_dict_put(e->d, i >= 0 && e->at < 0 ? i : e->at, x->lang, x->flags, x->word, x->say);
            tv_dict_free(&one);
            if (at < 0) {
                complain(dialog, L"There is no room for another word.");
                return TRUE;
            }
            if (i >= 0 && i != at) {
                tv_dict_remove(e->d, i);
                at -= i < at;
            }
            e->at = at;
            error = tv_dict_save(e->d);
            if (error != ERROR_SUCCESS) {
                complain_error(dialog, L"The dictionary could not be saved.", error);
                return TRUE;
            }
            hush();
            EndDialog(dialog, IDOK);
            return TRUE;
        case IDCANCEL:
            hush();
            EndDialog(dialog, IDCANCEL);
            return TRUE;
        }
        break;
    }
    return FALSE;
}

/* ---- the third page: the dictionary -------------------------------------- */

static void show_words(HWND page, const TvDict *d, int select)
{
    Line *lines = (Line *)malloc((size_t)(d->n + 1) * sizeof *lines);
    WCHAR lang[96];
    int i, kept = 0;

    if (lines == NULL)
        return;
    for (i = 0; i < d->n; i++) {
        const TvWord *w = &d->w[i];
        WCHAR *t = (WCHAR *)malloc((wcslen(w->word) + wcslen(w->say) + 128) * sizeof(WCHAR));

        if (t == NULL)
            continue;
        /* "SQL: sequel (American English)" */
        wcscpy(t, w->word);
        wcscat(t, w->flags & TV_W_PHONEMES ? L": phonemes " : L": ");
        wcscat(t, w->say);
        wide(w->lang[0] == '*' ? "All languages" : tvtts_language_name(w->lang), lang, 96);
        if (lang[0]) {
            wcscat(t, L" (");
            wcscat(t, lang);
            wcscat(t, L")");
        }
        lines[kept].text = t;
        lines[kept].name = (int)wcslen(w->word);
        lines[kept].data = i;
        kept++;
    }
    show(page, lines, kept, select);
}

static INT_PTR CALLBACK words_page(HWND page, UINT m, WPARAM w, LPARAM l)
{
    static TvDict d;
    WCHAR what[TV_WORD_MAX + 60];
    Editing e;
    LONG error;
    int at;

    (void)l;
    switch (m) {
    case WM_INITDIALOG:
        SetWindowSubclass(GetDlgItem(page, IDC_LIST), list_keys, 0, 0);
        tv_dict_free(&d);
        if (!tv_dict_load(&d))
            complain(page, L"The dictionary could not be read.");
        show_words(page, &d, -1);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(w) == IDC_LIST && HIWORD(w) == LBN_DBLCLK)
            w = IDC_EDIT;
        else if (HIWORD(w) != BN_CLICKED)
            return FALSE;
        e.d = &d;
        e.at = selected(page);
        switch (LOWORD(w)) {
        case IDC_NEW:
        case IDC_EDIT:
            if (LOWORD(w) == IDC_NEW)
                e.at = -1;
            else if (e.at < 0)
                return TRUE;
            if (DialogBoxParamW(g_inst, MAKEINTRESOURCEW(IDD_WORD), GetParent(page), word_editor,
                                (LPARAM)&e) == IDOK)
                show_words(page, &d, e.at);
            focus_list(page);
            return TRUE;
        case IDC_DELETE:
            if (e.at < 0)
                return TRUE;
            wcscpy(what, L"Delete ");
            wcscat(what, d.w[e.at].word);
            wcscat(what, L" from the dictionary?");
            if (ask(page, what, MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) == IDYES) {
                at = (int)SendDlgItemMessageW(page, IDC_LIST, LB_GETCURSEL, 0, 0);
                tv_dict_remove(&d, e.at);
                error = tv_dict_save(&d);
                if (error != ERROR_SUCCESS)
                    complain_error(page, L"The dictionary could not be saved.", error);
                show_words(page, &d, -2 - at);
            }
            focus_list(page);
            return TRUE;
        }
        break;
    }
    return FALSE;
}

/* ---- the window ---------------------------------------------------------- */

/* There is nothing to apply or to take back, so of the sheet's buttons there is one. */
static int CALLBACK on_sheet(HWND sheet, UINT m, LPARAM l)
{
    (void)l;
    if (m == PSCB_INITIALIZED) {
        ShowWindow(GetDlgItem(sheet, IDOK), SW_HIDE);
        SetDlgItemTextW(sheet, IDCANCEL, L"Close");
    }
    return 0;
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE before, LPWSTR command, int how)
{
    static const struct {
        int dialog;
        DLGPROC proc;
    } k_pages[3] = {
        { IDD_GENERAL, general_page }, { IDD_VOICES, voices_page }, { IDD_WORDS, words_page }
    };
    INITCOMMONCONTROLSEX have = { sizeof have, ICC_WIN95_CLASSES | ICC_STANDARD_CLASSES };
    PROPSHEETPAGEW pages[3];
    PROPSHEETHEADERW sheet;
    HWND there;
    int i;

    (void)before; (void)command; (void)how;
    g_inst = inst;
    CreateMutexW(NULL, FALSE, L"OpenTV.Settings");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        there = FindWindowW(L"#32770", TITLE);
        if (there != NULL) {
            SetForegroundWindow(GetLastActivePopup(there));
            return 0;
        }
    }
    InitCommonControlsEx(&have);

    memset(pages, 0, sizeof pages);
    for (i = 0; i < 3; i++) {
        pages[i].dwSize = sizeof pages[i];
        pages[i].hInstance = inst;
        pages[i].pszTemplate = MAKEINTRESOURCEW(k_pages[i].dialog);
        pages[i].pfnDlgProc = k_pages[i].proc;
    }
    memset(&sheet, 0, sizeof sheet);
    sheet.dwSize = sizeof sheet;
    sheet.dwFlags = PSH_PROPSHEETPAGE | PSH_NOAPPLYNOW | PSH_NOCONTEXTHELP | PSH_USECALLBACK;
    sheet.hInstance = inst;
    sheet.pszCaption = TITLE;
    sheet.nPages = 3;
    sheet.ppsp = pages;
    sheet.pfnCallback = on_sheet;
    PropertySheetW(&sheet);
    hush();
    return 0;
}
