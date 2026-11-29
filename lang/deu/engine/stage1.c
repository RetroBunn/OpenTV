/*
 * Stage 1: word boundaries and the exception lexicon.
 *
 * Stage 0 has turned letters into phonemes; stage 1 finds where one word ends
 * and the next begins, marks the boundary with a '&', and looks the word up in
 * the lexicon that overrides the rules.
 */
#include "de_engine.h"

/* @0x10048f08 */
extern const uint8_t g_10048f08[0x300];

/*: the two ways this file indexes the flag table; see lang/spa/engine/adjust.c. */
static int32_t s1_cls0(uint8_t v)
{
    return (int32_t)(int16_t)(int8_t)v;
}

static int32_t s1_cls200(uint8_t v)
{
    return (int32_t)(int16_t)((int16_t)(int8_t)v | 0x200);
}
/* @0x1002d000 */
extern const tv_ref g_lex_table[9996];
/* @0x10036c40 */
extern int32_t g_lex_count;
/* @0x10036c68 */
extern uint8_t g_lex_cs[24];

/* The DLL's own bsearch, so that which of several equal elements comes back
 * is the original's answer and not the host runtime's. */
/* @0x100230e4 */
extern void *TV_CDECL tv_bsearch(const void *key, const void *base, size_t n,
                                 size_t width,
                                 int (TV_CDECL *cmp)(const void *,
                                                     const void *));

/* What the search is given, rather than what it searches: see lex_cmp. */
typedef struct { const char *key; } LexProbe;

/*
 * The lexicon is shared between engine instances, so lookups are serialised --
 * in the DLL, where the loader initialised the critical section at 0x10036c68
 * and every engine in the process shared one table.  A standalone build has no
 * one to have initialised it and no other instance to race with, so the lock is
 * nothing there; src/engine/lexicon.c does the same for English.
 */
#if defined(TV_HOOK_BUILD)
void TV_STDCALL EnterCriticalSection(void *cs);
void TV_STDCALL LeaveCriticalSection(void *cs);
#define Lexicon_Lock()    EnterCriticalSection(g_lex_cs)
#define Lexicon_Unlock()  LeaveCriticalSection(g_lex_cs)
#else
#define Lexicon_Lock()    ((void)0)
#define Lexicon_Unlock()  ((void)0)
#endif

/*: the comparison the lexicon is sorted by: the two elements' first member,
 * as strings, byte by byte unsigned.  The original unrolls it two bytes at a
 * time; the answer is the same.
 *
 * The two sides are not the same kind of thing.  bsearch passes the key it was
 * given first and a table element second, and the key here is a probe this file
 * built on its own stack, so its spelling is a plain pointer while the table's
 * is a stored address.  Making the probe a stored address instead would mean
 * turning a stack pointer into a 32-bit offset, which does not survive 64 bits.
 */
static int TV_CDECL lex_cmp(const void *a, const void *b)
{
    const uint8_t *p = (const uint8_t *)((const LexProbe *)a)->key;
    const uint8_t *q = (const uint8_t *)TV_REF(char, *(const tv_ref *)b);

    while (*p == *q) {
        if (*p == 0)
            return 0;
        p++;
        q++;
    }
    return *p < *q ? -1 : 1;
}

/*
 * The word between stage 1's two cursors, looked up in the exception lexicon.
 *
 * The characters from d14 up to d18 are collected into a key -- forty at most,
 * and more than that gives up -- and looked up.  A miss changes nothing and
 * returns 0.  A hit replaces the whole run of nodes with one node per
 * character of the replacement, and the digits in it are stress marks rather
 * than phonemes: a '1' after a character sets that node's level from s1_322
 * and s1_323, a '2' sets level 1, and a '0' sets none.  If the replacement
 * carries no '1' at all, a vowel in it gets the level instead: the first that
 * row 4 of the flag table does not mark 0x40, or failing that the first that
 * it does.  Spanish simply takes the first vowel; the second choice is where
 * its code has a variable that is never anything but null.
 *
 * s1_338 and s1_33c follow d14 and d18 when they were already pointing at
 * them, so that a caller holding either keeps hold of the new nodes.
 */
/* @0x10001040 */
uint8_t TV_THISCALL Stage1_Lexicon(Engine *self)
{
    StageCtx *st = &self->stage_ctx[1];
    LexProbe probe;
    char repl[0x2c];
    char key[0x29];
    const tv_ref *found;
    Node *end, *at, *last, *vowel = NULL, *weak = NULL;
    int32_t flag_ctl = 0, flag_cur = 0;
    int32_t n = 0, i, len;
    uint8_t seen1 = 0;

    end = st->d18;
    if (self->s1_33c != end)
        flag_ctl = 1;
    at = st->d14;
    if (self->s1_338 != at)
        flag_cur = 1;

    if (end->next != at) {
        for (;;) {
            if (n >= 0x28)
                return 0;
            key[n++] = (char)at->value;
            at = at->next;
            if (end->next == at)
                break;
        }
    }

    probe.key = key;
    Lexicon_Lock();
    key[n] = 0;
    found = (const tv_ref *)tv_bsearch(&probe, g_lex_table,
                                       (size_t)g_lex_count, 8, lex_cmp);
    if (found != NULL)
        strcpy(repl, TV_REF(char, found[1]));
    Lexicon_Unlock();
    if (found == NULL)
        return 0;

    at = st->d14;
    if (st->d18 != at)
        do {
            at = Engine_NodeFree(self, at, 1);
        } while (st->d18 != at);

    last = Engine_NodeFree(self, at, 0);
    st->d14 = last;
    len = (int32_t)strlen(repl);
    for (i = 0; i < len; i++) {
        uint8_t c = (uint8_t)repl[i];
        uint8_t nx;

        if (c == '1' || c == '2' || c == '0')
            continue;
        last = Engine_NodeAlloc(self, last, 1, 3, c);
        nx = (uint8_t)repl[i + 1];
        if (nx == '1') {
            int32_t lv;

            seen1 = 1;
            if (self->s1_322 == 1)
                lv = 3;
            else
                lv = self->s1_323 == 1 ? 1 : 2;
            last->flags = (last->flags & ~0x18u) | ((uint32_t)lv << 3);
            i++;
        } else if (nx == '2') {
            last->flags = (last->flags & ~0x10u) | 8u;
            i++;
        } else if (nx == '0') {
            i++;
        } else if (seen1 != 1 &&
                   (g_10048f08[s1_cls0(last->value)] & 1) && vowel == NULL) {
            if (!(g_10048f08[s1_cls200(last->value)] & 0x40))
                vowel = last;
            else if (weak == NULL)
                weak = last;
        }
    }

    at = st->d14;
    st->d18 = last;
    st->d14 = at->next;
    if (flag_cur == 0)
        self->s1_338 = at->next;
    if (flag_ctl == 0)
        self->s1_33c = last;

    if (seen1 == 1)
        return 1;
    if (vowel == NULL)
        vowel = weak;
    if (vowel == NULL)
        return 1;
    if (self->s1_322 == 1)
        vowel->flags |= 0x18u;
    else if (self->s1_323 == 1)
        vowel->flags = (vowel->flags & ~0x10u) | 8u;
    else
        vowel->flags = (vowel->flags & ~8u) | 0x10u;
    return 1;
}
