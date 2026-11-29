/*
 * The letter rules: how a morph that no dictionary has is said.
 *
 * Each letter that is not settled has a function, and most of them look no
 * further than the letter after.  Whether a vowel is long is one question for
 * all of them (Letters_Long): it is before an h, before another of itself, and
 * before one consonant and not two.  Afterwards Letters_Final goes over the
 * word and takes the voice from b, d, g, v and z where a morph or a word ends,
 * and turns n before g or k into ng.
 */
#include "de_engine.h"

#if defined(TV_HOOK_BUILD)
/* @0x100432c8 */
extern Cell g_cells[50];
#define CELLS   g_cells
#else
#define CELLS   (self->s1_cells)
#endif

#define C_MORPH   0x07
#define C_FIRST   0x08
#define C_VOWEL   0x40

/* @0x10013290 */
uint8_t TV_THISCALL Letters_Long(Engine *self, uint8_t ch, uint8_t next,
                                 Cell *n, Cell *nn)
{
    (void)self;
    if (next == 'H' || n == NULL)
        return 1;
    if (next == 'X' || next == 'P')
        return 0;
    if (next == ch || nn == NULL)
        return 1;
    if ((n->fl & C_VOWEL) || (nn->fl & C_VOWEL))
        return 1;
    return (uint8_t)((n->fl & 0x10) >> 4);
}

/* @0x100128a0 */
void TV_THISCALL Letter_A(Engine *self)
{
    Cell *c = self->s1_c, *lim = self->s1_8814;
    Cell *n = c + 1, *nn = c + 2, *nnn = c + 3 < lim ? c + 3 : NULL;
    uint8_t a = 0, b = 0;

    if (n < lim) {
        a = n->ch;
        if (nn < lim)
            b = nn->ch;
        else
            nn = NULL;
    } else {
        n = NULL;
        nn = NULL;
    }
    if (a == 'E') {
        if (b == 'U') {
            c->ph = 'g';
            n->ph = 0;
            nn->ph = 0;
            self->s1_c = nn;
            return;
        }
        c->ph = Letters_Long(self, c->ch, b, nn, nnn) == 1 ? 'h' : 'W';
        n->ph = 0;
        self->s1_c = n;
        return;
    }
    if (a == 'I' || a == 'Y') {
        c->ph = 'd';
        n->ph = 0;
        self->s1_c = n;
        return;
    }
    if (a == 'U') {
        c->ph = 'f';
        n->ph = 0;
        self->s1_c = n;
        return;
    }
    c->ph = Letters_Long(self, c->ch, a, n, nn) == 1 ? 'a' : 'A';
}

/* @0x100129c0 */
void TV_THISCALL Letter_E(Engine *self)
{
    Cell *c = self->s1_c, *lim = self->s1_8814;
    Cell *n = c + 1, *nn = c + 2;
    uint8_t a = 0, b = 0;

    if (n < lim) {
        a = n->ch;
        if (nn < lim)
            b = nn->ch;
        else
            nn = NULL;
    } else {
        n = NULL;
        nn = NULL;
    }
    if (a == 'I' || a == 'Y' || a == 'U') {
        c->ph = a == 'U' ? 'g' : 'd';
        n->ph = 0;
        self->s1_c = n;
        return;
    }
    if (a == 'H' || a == 'E') {
        c->ph = 'e';
        n->ph = 0;
        self->s1_c = n;
        if (b == 'E') {
            nn->ph = '@';
            self->s1_c = nn;
        }
        self->s1_881c = 0;
        return;
    }
    if ((c->fl & C_MORPH) == 1 || (c[1].fl & C_FIRST))
        c->ph = '@';
    else if (self->s1_8818 == 0)
        c->ph = Letters_Long(self, c->ch, a, n, nn) == 1 ? 'e' : 'E';
    else
        c->ph = 'E';
}

/* @0x10012af0 */
void TV_THISCALL Letter_I(Engine *self)
{
    Cell *c = self->s1_c, *lim = self->s1_8814;
    Cell *n = c + 1, *nn = c + 2;
    uint8_t a = 0;

    if (lim > n) {
        a = n->ch;
        if (lim <= nn)
            nn = NULL;
    } else {
        n = NULL;
        nn = NULL;
    }
    if (a == 'E') {
        c->ph = 'i';
        n->ph = 0;
        self->s1_c = n;
        return;
    }
    c->ph = Letters_Long(self, c->ch, a, n, nn) == 1 ? 'i' : 'I';
}

/* @0x10012b60 */
void TV_THISCALL Letter_O(Engine *self)
{
    Cell *c = self->s1_c, *lim = self->s1_8814;
    Cell *next = c + 1;
    Cell *n = next, *nn = c + 2, *nnn = c + 3;
    uint8_t a, b;

    if (lim <= n) {
        n = NULL;
        nn = NULL;
        nnn = NULL;
    } else if (nn >= lim) {
        nn = NULL;
        nnn = NULL;
    }
    if (nnn != NULL && lim <= nnn)
        nnn = NULL;
    a = n != NULL ? n->ch : 0;
    b = nn != NULL ? nn->ch : 0;
    if (a == 'E') {
        c->ph = Letters_Long(self, c->ch, b, nn, nnn) == 1 ? 'p' : 'C';
        n->ph = 0;
        self->s1_c = n;
        return;
    }
    if (next->ch == 'E' && self->s1_end > next && c == CELLS + 1 &&
        CELLS[0].ch == 'K') {
        /* "koe-" though a morph begins at the e */
        c->ph = 'C';
        next->ph = 0;
        self->s1_c = next;
        self->s1_8814 = next + 1;
        return;
    }
    c->ph = Letters_Long(self, c->ch, a, n, nn) == 1 ? 'o' : 'O';
}

/* @0x10012c80 */
void TV_THISCALL Letter_U(Engine *self)
{
    Cell *c = self->s1_c, *lim = self->s1_8814;
    Cell *n = c + 1, *nn = c + 2, *nnn = c + 3;
    uint8_t a, b, d;

    if (n >= lim)
        n = nn = nnn = NULL;
    else if (nn >= lim)
        nn = nnn = NULL;
    else if (nnn >= lim)
        nnn = NULL;
    a = n != NULL ? n->ch : 0;
    b = nn != NULL ? nn->ch : 0;
    d = nnn != NULL ? nnn->ch : 0;
    if (a == 'E') {
        if (nnn != NULL && b == 'C' && d == 'H')
            c->ph = 'y';
        else
            c->ph = Letters_Long(self, c->ch, b, nn, nnn) == 1 ? 'y' : 'Y';
        n->ph = 0;
        self->s1_c = n;
        return;
    }
    if (a == 'C' && b == 'H') {
        c->ph = 'u';
        return;
    }
    c->ph = Letters_Long(self, c->ch, a, n, nn) == 1 ? 'u' : 'U';
}

/* @0x10012db0 */
void TV_THISCALL Letter_Y(Engine *self)
{
    Cell *c = self->s1_c, *lim = self->s1_8814;
    Cell *n = c + 1, *nn = c + 2;

    if (lim <= n) {
        n = NULL;
        nn = NULL;
    } else if (nn >= lim) {
        /* the original loses the wrong one of the two */
        n = NULL;
    }
    if (!(c->fl & C_VOWEL))
        c->ph = 'J';
    else if (n == NULL)
        c->ph = 'i';
    else
        c->ph = Letters_Long(self, c->ch, n->ch, n, nn) == 1 ? 'y' : 'Y';
}

/* @0x10012e20 */
void TV_THISCALL Letter_B(Engine *self)
{
    self->s1_c->ph = 'B';
}

/* a cell is said as `v`, and the one after it, and this one's cursor, as
 * nothing more */
static void take(Engine *self, Cell *c, uint8_t v, Cell *last)
{
    c->ph = v;
    last->ph = 0;
    self->s1_c = last;
}

/*
 * The c, and all the ways of ch: k at the front of a word before a consonant,
 * an a or an o, and before an s; the ach-sound after a, o and u; and the
 * ich-sound otherwise.  The letter three along is meant to be looked at for a
 * t and is never it: the original puts the next letter there instead.
 */
/* @0x10012e30 */
void TV_THISCALL Letter_C(Engine *self)
{
    Cell *c = self->s1_c, *lim = self->s1_8814;
    Cell *n = c + 1, *nn = c + 2, *nnn = c + 3;
    uint8_t a = 0, b = 0, d = 0;

    if (n < lim) {
        a = n->ch;
        if (nn < lim) {
            b = nn->ch;
            if (nnn < lim)
                d = a;
        }
    }
    if (a == 'H') {
        uint8_t p = 0, pp = 0;

        if ((c->fl & C_FIRST) && b != 0) {
            take(self, c, (nn->fl & C_VOWEL) && b != 'A' && b != 'O' &&
                          b != 'U' ? 'x' : 'K', n);
            if ((nn->fl & C_VOWEL) && b == 'U')
                c->ph = 'K';
            return;
        }
        if ((b == 'S' && d != 'T') ||
            (nn->ch == 'S' && d != 'T' && self->s1_end == nnn)) {
            c->ph = 'K';
            nn->ph = 'S';
            n->ph = 0;
            self->s1_c = nn;
            return;
        }
        if (c - 1 >= self->s1_8810) {
            p = c[-1].ch;
            if (c - 2 >= self->s1_8810)
                pp = c[-2].ch;
        }
        if ((p == 'A' || p == 'O' || p == 'U') && !(p == 'U' && pp == 'E'))
            take(self, c, 'X', n);
        else
            take(self, c, 'x', n);
        return;
    }
    if (a == 'C' || a == 'K') {
        take(self, c, 'K', n);
        return;
    }
    if (((a == 'A' || a == 'O') && b == 'E') || a == 'E' || a == 'I' || a == 'Y')
        c->ph = 'c';
    else
        c->ph = 'K';
}

/* @0x10013000 */
void TV_THISCALL Letter_D(Engine *self)
{
    self->s1_c->ph = 'D';
}

/* @0x10013010 */
void TV_THISCALL Letter_F(Engine *self)
{
    self->s1_c->ph = 'F';
}

/* @0x10013020 */
void TV_THISCALL Letter_G(Engine *self)
{
    self->s1_c->ph = 'G';
}

/* @0x10013030 */
void TV_THISCALL Letter_H(Engine *self)
{
    Cell *c = self->s1_c;

    c->ph = self->s1_8814 > c + 1 && (c[1].fl & C_VOWEL) ? 'H' : 0;
}

/* @0x10013060 */
void TV_THISCALL Letter_J(Engine *self)
{
    self->s1_c->ph = 'J';
}

/* @0x10013070 */
void TV_THISCALL Letter_K(Engine *self)
{
    self->s1_c->ph = 'K';
}

/* @0x10013080 */
void TV_THISCALL Letter_L(Engine *self)
{
    self->s1_c->ph = 'L';
}

/* @0x10013090 */
void TV_THISCALL Letter_M(Engine *self)
{
    self->s1_c->ph = 'M';
}

/* @0x100130a0 */
void TV_THISCALL Letter_N(Engine *self)
{
    self->s1_c->ph = 'N';
}

/* @0x100130b0 */
void TV_THISCALL Letter_P(Engine *self)
{
    Cell *c = self->s1_c;

    if (self->s1_8814 >= c + 1 && c[1].ch == 'H')
        take(self, c, 'F', c + 1);
    else
        c->ph = 'P';
}

/* @0x100130e0 */
void TV_THISCALL Letter_Q(Engine *self)
{
    Cell *c = self->s1_c;

    c->ph = 'K';
    if (self->s1_8814 > c + 1 && c[1].ch == 'U') {
        c[1].ph = 'V';
        self->s1_c = c + 1;
    }
}

/* @0x10013110 */
void TV_THISCALL Letter_R(Engine *self)
{
    Cell *c = self->s1_c;

    c->ph = 'r';
    if (self->s1_8814 > c + 1 && c[1].ch == 'H')
        take(self, c, 'r', c + 1);
}

/* @0x10013140 */
void TV_THISCALL Letter_S(Engine *self)
{
    Cell *c = self->s1_c, *lim = self->s1_8814;
    Cell *n = c + 1, *nn = c + 2;
    uint8_t a, b;

    if (n >= lim)
        n = nn = NULL;
    else if (nn >= lim)
        nn = NULL;
    a = n != NULL ? n->ch : 0;
    b = nn != NULL ? nn->ch : 0;
    if (a == 'C' && b == 'H') {
        n->ph = 0;
        take(self, c, 's', nn);
        return;
    }
    if ((a == 'T' || a == 'P') && (c->fl & C_FIRST) && !(c->fl & C_MORPH))
        c->ph = 's';
    else
        c->ph = n != NULL && !(n->fl & C_VOWEL) ? 'S' : 'Z';
}

/* @0x100131d0 */
void TV_THISCALL Letter_T(Engine *self)
{
    Cell *c = self->s1_c;
    uint8_t a = self->s1_8814 > c + 1 ? c[1].ch : 0;

    if (a == 'Z') {
        c->ph = 0;
        return;
    }
    c->ph = 'T';
    if (a == 'H')
        take(self, c, 'T', c + 1);
}

/* @0x10013210 */
void TV_THISCALL Letter_V(Engine *self)
{
    Cell *c = self->s1_c;
    Cell *p = self->s1_8810 < c ? c - 1 : NULL;
    Cell *n = self->s1_end > c + 1 ? c + 1 : NULL;

    if ((p != NULL && !(p->fl & C_VOWEL)) || (c->fl & C_FIRST))
        c->ph = 'F';
    else
        c->ph = n != NULL && (n->fl & C_VOWEL) ? 'V' : 'F';
}

/* @0x10013260 */
void TV_THISCALL Letter_W(Engine *self)
{
    self->s1_c->ph = 'V';
}

/* @0x10013270 */
void TV_THISCALL Letter_X(Engine *self)
{
    self->s1_c->ph = 'Q';
}

/* @0x10013280 */
void TV_THISCALL Letter_Z(Engine *self)
{
    self->s1_c->ph = 'c';
}

/* One morph.  A letter that is the same as the one before is said as nothing. */
/* @0x10012660 */
void TV_THISCALL Letters_Morph(Engine *self)
{
    self->s1_c = self->s1_8810;
    self->s1_881c = 0;
    self->s1_8818 = 0;
    for (; self->s1_8814 > self->s1_c; self->s1_c++) {
        uint8_t ch = self->s1_c->ch;

        if (self->s1_881c == ch) {
            self->s1_c->ph = 0;
        } else {
            switch (ch) {
            case 'A': Letter_A(self); self->s1_8818++; break;
            case 'B': Letter_B(self); break;
            case 'C': Letter_C(self); break;
            case 'D': Letter_D(self); break;
            case 'E':
                Letter_E(self);
                self->s1_8818++;
                if (self->s1_881c == 0)
                    continue;
                break;
            case 'F': Letter_F(self); break;
            case 'G': Letter_G(self); break;
            case 'H': Letter_H(self); break;
            case 'I': Letter_I(self); self->s1_8818++; break;
            case 'J': Letter_J(self); break;
            case 'K': Letter_K(self); break;
            case 'L': Letter_L(self); break;
            case 'M': Letter_M(self); break;
            case 'N': Letter_N(self); break;
            case 'O': Letter_O(self); self->s1_8818++; break;
            case 'P': Letter_P(self); break;
            case 'Q': Letter_Q(self); break;
            case 'R': Letter_R(self); break;
            case 'S': Letter_S(self); break;
            case 'T': Letter_T(self); break;
            case 'U': Letter_U(self); self->s1_8818++; break;
            case 'V': Letter_V(self); break;
            case 'W': Letter_W(self); break;
            case 'X': Letter_X(self); break;
            case 'Y': Letter_Y(self); self->s1_8818++; break;
            case 'Z': Letter_Z(self); break;
            default: break;
            }
        }
        self->s1_881c = self->s1_c->ch;
    }
}

/* @0x100125d0 */
void TV_THISCALL Letters_Word(Engine *self)
{
    self->s1_c = CELLS;
    while (self->s1_end > self->s1_c) {
        Cell *from = self->s1_c;

        self->s1_8810 = from;
        self->s1_c = from + 1;
        while (!(self->s1_c->fl & C_FIRST) && self->s1_end > self->s1_c)
            self->s1_c++;
        self->s1_8814 = self->s1_c;
        if (!(from->fl & 0x20))
            Letters_Morph(self);
        self->s1_c = self->s1_8814;
    }
}

/* The next cell that is said as something; NULL at the end. */
static Cell *sounding(Engine *self)
{
    Cell *c = self->s1_c + 1;

    while (c->ph == 0) {
        if (self->s1_end == c)
            return NULL;
        c++;
    }
    return self->s1_end == c ? NULL : c;
}

/* Is this the end of something, or before a consonant? */
/* @0x100124f0 */
uint8_t TV_THISCALL Final_Soft(Engine *self)
{
    Cell *c = sounding(self);

    if (c == NULL)
        return 1;
    if (c->fl & C_FIRST) {
        uint8_t k = c->fl & C_MORPH;

        if (k == 0 || k == 2 || k == 4)
            return 1;
    }
    return !(c->fl & C_VOWEL);
}

/* ... the end of something, or before an s, z, t or d? */
/* @0x10012550 */
uint8_t TV_THISCALL Final_Hard(Engine *self)
{
    Cell *c = sounding(self);

    if (c == NULL)
        return 1;
    if (c->fl & C_FIRST) {
        uint8_t k = c->fl & C_MORPH;

        return !((c->fl & C_VOWEL) && (k == 1 || k == 3));
    }
    return c->ph == 'S' || c->ph == 'Z' || c->ph == 'T' || c->ph == 'D';
}

/* n before g and k */
/* @0x10012290 */
void TV_THISCALL Final_N(Engine *self)
{
    Cell *c = self->s1_c, *n = sounding(self);

    if (n == NULL)
        return;
    if ((n->ph == 'G' || n->ph == 'K') && !(n->fl & C_FIRST)) {
        c->ph = '~';
        if (n->ph == 'G')
            n->ph = 0;
    }
}

/* @0x10012330 */
void TV_THISCALL Final_Z(Engine *self)
{
    if (Final_Soft(self) == 1)
        self->s1_c->ph = 'S';
}

/* @0x10012350 */
void TV_THISCALL Final_V(Engine *self)
{
    if (Final_Soft(self) == 1)
        self->s1_c->ph = 'F';
}

/* @0x10012370 */
void TV_THISCALL Final_R(Engine *self)
{
    self->s1_c->ph = Final_Soft(self) == 1 ? 'r' : 'R';
}

/* @0x10012390 */
void TV_THISCALL Final_B(Engine *self)
{
    if (Final_Hard(self) == 1)
        self->s1_c->ph = 'P';
}

/* @0x100123b0 */
void TV_THISCALL Final_D(Engine *self)
{
    if (Final_Hard(self) == 1)
        self->s1_c->ph = 'T';
}

/* The g: the ich-sound after a short i that is not the word's first vowel and
 * not before r or l, and k otherwise -- but not in "Gramm". */
/* @0x100123d0 */
void TV_THISCALL Final_G(Engine *self)
{
    int hard = Final_Hard(self) == 1;
    Cell *c = self->s1_c;

    if (hard) {
        if (c[-1].ph == 'I') {
            Cell *q;
            int ich = 0;

            if (c[1].ch != 'R' && c[1].ch != 'L')
                for (q = CELLS; q < c; q++)
                    if ((q->fl & C_VOWEL) && c - 1 > q) {
                        ich = 1;
                        break;
                    }
            c->ph = ich ? 'x' : 'K';
            return;
        }
        if (c + 5 == self->s1_end && c->ch == 'G' && c[1].ch == 'R' &&
            c[2].ch == 'A' && c[3].ch == 'M' && c[4].ch == 'M')
            c->ph = 'G';
        else
            c->ph = 'K';
        return;
    }
    if (c == CELLS && c[1].ph == 's')
        c->ph = 'K';
}

/* "theo-" keeps its e. */
/* @0x10012250 */
void TV_THISCALL Final_T(Engine *self)
{
    Cell *c = self->s1_c;

    if (c == CELLS && self->s1_end > c + 3 && c[1].ch == 'H' &&
        c[2].ch == 'E' && c[3].ch == 'O')
        c[2].ph = 'e';
}

/* @0x10012190 */
void TV_THISCALL Letters_Final(Engine *self)
{
    self->s1_c = CELLS;
    while (self->s1_end != self->s1_c) {
        Cell *c = self->s1_c;

        if (!(c->fl & C_VOWEL)) {
            switch (c->ph) {
            case 'N': Final_N(self); break;
            case 'Z': Final_Z(self); break;
            case 'V': Final_V(self); break;
            case 'R':
            case 'r': Final_R(self); break;
            case 'B': Final_B(self); break;
            case 'D': Final_D(self); break;
            case 'G': Final_G(self); break;
            case 'T': Final_T(self); break;
            default: break;
            }
        }
        self->s1_c++;
    }
}
