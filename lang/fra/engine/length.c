/*
 * How long a phoneme is.
 *
 * Each has a length of its own, in hundredths of a frame or so, and a number of
 * 64ths to take of it that begins as 64.  For a vowel what comes after it
 * changes that number.  For a consonant the cluster it is in does, and first
 * the cluster has to be divided between the syllable before and the one after:
 * a list says which can begin one.  Then come where in the word and phrase it
 * is, and the speed.
 */
#include "fr_engine.h"

/* @0x100506f0 */
extern const uint8_t g_100506f0[0x300];

/* The phoneme flag table's rows, with the character sign-extended as the
 * original does it. */
#define F0(v)    g_100506f0[(int32_t)(int8_t)(v)]
#define F80(v)   g_100506f0[(int32_t)(int8_t)(v) | 0x80]
#define F100(v)  g_100506f0[(int32_t)(int8_t)(v) | 0x100]
#define F180(v)  g_100506f0[(int32_t)(int8_t)(v) | 0x180]
#define F200(v)  g_100506f0[(int32_t)(int8_t)(v) | 0x200]

/* @0x1004d348 */
extern const uint32_t g_rate_pct[26];
/* @0x1004d3b0 */
extern const double g_begin_bo;

/* v times k 64ths, towards nought */
#define PCT(v, k)  ((int32_t)((uint32_t)(v) * (uint32_t)(k)) / 64)

/*
 * OpenTV: TVTTS_EXT_RATE.  The table has twenty-six rows and the original reads on
 * past it, where there is a double, and comes out with a length the tracks can
 * never hold.  With the extension on the last row is used, and what comes of it is
 * made shorter, least lengths and all, down to two frames: 100 in a hundred at the
 * last row to 40 at 400 wpm.
 */
#define FR_RATE_ROWS 26

static uint32_t rate_pct(int32_t i)
{
    return g_rate_pct[tv_fr_ext_rate && i >= FR_RATE_ROWS ? FR_RATE_ROWS - 1 : i];
}

/* what of it, in hundredths */
static int32_t past_last_row(int32_t i)
{
    if (!tv_fr_ext_rate || i < FR_RATE_ROWS)
        return 100;
    if (i > FR_RATE_ROW_MAX)
        i = FR_RATE_ROW_MAX;
    return 100 - (i - (FR_RATE_ROWS - 1)) * 60 / (FR_RATE_ROW_MAX - (FR_RATE_ROWS - 1));
}

static uint32_t rate_scale(int32_t i, uint32_t frames)
{
    if (!tv_fr_ext_rate || i < FR_RATE_ROWS)
        return frames;
    frames = frames * (uint32_t)past_last_row(i) / 100u;
    return frames < 2 ? 2 : frames;
}

/* OpenTV: milliseconds to frames, at the voice's speed, and longer in a very short phrase, as
 * Length_Phrase has it.  What is less than a frame is left for the next sound.  The engine's
 * least lengths, and its rounding up, keep fast speech slower than the table says, and that is
 * added here, so that a speed is as fast as it was. */
int32_t TV_THISCALL fr_length_at_speed(Engine *self, int32_t ms, int32_t least)
{
    int32_t row = self->stage_ctx[2].rate_index, past = past_last_row(row), n;
    int32_t pct = (int32_t)rate_pct(row < FR_RATE_ROWS ? row : FR_RATE_ROWS - 1);

    if (!tv_fr_ext_fine) {              /* nothing plays it faster, so it is shorter */
        ms = ms * 100 / RHY_PACE;
        least = least * 100 / RHY_PACE;
    }
    ms = pct * ms / 100 + (110 - pct) / (pct < 110 ? 10 : 20);
    if (ms < least)
        ms = least;
    if (self->d2_8b06 != 0)
        ms = PCT(self->d2_8b08 + 0x40, ms);
    least = 3;
    if (past < 100) {
        ms = (ms - 5) * past / 100;     /* rate_scale rounds down */
        least = 2;
    }
    ms += self->rhy_rest;
    n = (ms + 5) / 10;
    n = n < least ? least : n;
    self->rhy_rest = ms - 10 * n;
    if (self->rhy_rest < -5)
        self->rhy_rest = -5;
    return n;
}

/* The clusters that can begin a syllable. */
static const char two[] =
    "BLBRBWBhBYCWChCYDRDWDhDYFLFRFWFh"
    "FYGLGRGWJWJhJYKLKMKRKWKhKYLWLhLY"
    "MWMhMYNWNhNYPLPRPSPWPhPYRWRhRYSF"
    "SKSLSMSNSPSTSVSWShSYTRTSTWThTYVR"
    "VWVY";
static const char three[] =
    "BRWBRhDRWDRhFRWFRhGLWGRWKLWKRWPLWPLh"
    "PRWSKRSKWSPLSTRTRW";

/* The consonants that can be first, second and third in one, in order. */
static const char firsts[] = "BCDFGJKLMNPRSTV";
static const char seconds[] = "FKLMNPRSTVWhY";
static const char thirds[] = "?LRWh";

/*
 * A cluster's place in the table.  An x among them, the moment of silence that
 * Stage2_Releases puts in, is passed over.
 */
/* @0x100131a0 */
int32_t TV_THISCALL Cluster_Index(Engine *self, int32_t n, uint8_t a, uint8_t b,
                                  uint8_t c, uint8_t d)
{
#define CL(v, k)  self->d2_class[(v) & 0x7f][k]
    switch (n) {
    case 2:
        if (b == 'x')
            return 0xf;
        return CL(b, 1) * 16 + CL(a, 0);
    case 3:
        if (b == 'x')
            return CL(c, 1) * 16 + CL(a, 0);
        return (CL(c, 2) * 14 + CL(b, 1)) * 16 + CL(a, 0);
    case 4:
        if (b == 'x')
            return (CL(d, 2) * 14 + CL(c, 1)) * 16 + CL(a, 0);
        if (c == 'x')
            return (CL(d, 2) * 14 + CL(b, 1)) * 16 + CL(a, 0);
        return 0xf;
    default:
        return n;
    }
}

/* @0x10012770 */
void TV_THISCALL Stage2_InitClusters(Engine *self)
{
    int i;

    for (i = 0; i < 128; i++) {
        self->d2_class[i][0] = 0xf;
        self->d2_class[i][1] = 0xd;
        self->d2_class[i][2] = 5;
    }
    self->d2_class['x'][0] = 0;
    self->d2_class['x'][1] = 0;
    self->d2_class['x'][2] = 0;
    for (i = 0; firsts[i] != 0; i++)
        self->d2_class[(uint8_t)firsts[i]][0] = i;
    for (i = 0; seconds[i] != 0; i++)
        self->d2_class[(uint8_t)seconds[i]][1] = i;
    for (i = 1; thirds[i] != 0; i++)
        self->d2_class[(uint8_t)thirds[i]][2] = i;
    memset(self->d2_cluster, 0, sizeof self->d2_cluster);
    for (i = 0; two[i] != 0; i += 2)
        self->d2_cluster[Cluster_Index(self, 2, (uint8_t)two[i],
                                       (uint8_t)two[i + 1], 0, 0)] = 1;
    for (i = 0; three[i] != 0; i += 3)
        self->d2_cluster[Cluster_Index(self, 3, (uint8_t)three[i],
                                       (uint8_t)three[i + 1],
                                       (uint8_t)three[i + 2], 0)] = 1;
}

static int begins(Engine *self, int32_t n, uint8_t a, uint8_t b, uint8_t c,
                  uint8_t d)
{
    return self->d2_cluster[Cluster_Index(self, n, a, b, c, d)] != 0;
}

/* From '@' on; those that are not phonemes are left as they were, which is
 * nought. */
static const uint8_t lengths[0x3f] = {
    70, 90, 109, 176, 109, 140, 176, 109, 0, 90, 150, 116,
    101, 108, 123, 140, 116, 90, 133, 176, 116, 90, 115, 143,
    0, 143, 128, 0, 0, 0, 0, 0, 0, 140, 200, 200,
    200, 90, 0, 0, 143, 200, 0, 0, 0, 0, 80, 90,
    0, 90, 113, 0, 0, 90, 0, 25, 30, 0, 0, 0,
    30, 0, 142,
};

/* @0x10013040 */
void TV_THISCALL Stage2_InitLengths(Engine *self)
{
    int i;

    for (i = 0; i < 0x3f; i++)
        if (lengths[i] != 0)
            self->d2_base[i] = lengths[i];
}

/*
 * Divide a cluster of d2_9894 consonants, of which this is the first, between
 * two syllables: d2_9890 to the one before and d2_9894 left for the one after.
 */
/* @0x10013310 */
void TV_THISCALL Cluster_Divide(Engine *self)
{
    uint8_t a = self->d2_val, b = self->d2_n1v, c = self->d2_n2v, d = self->d2_n3v;
    int32_t n = self->d2_9894;

    if (n == 1 || n > 4) {
        self->d2_9888 = 0;
        self->d2_9890 = n;
        self->d2_9894 = 0;
        return;
    }
    if (n == 2) {
        if (begins(self, 2, a, b, 0, 0)) {
            self->d2_9888 = 1;
            self->d2_9889 = 1;
        } else {
            self->d2_9888 = 0;
        }
        self->d2_9890 = 2;
        self->d2_9894 = 0;
    } else if (n == 3) {
        if (begins(self, 3, a, b, c, 0)) {
            self->d2_9890 = 3;
            self->d2_9894 = 0;
            self->d2_9888 = 1;
            self->d2_9889 = 1;
        } else if (begins(self, 2, b, c, 0, 0)) {
            self->d2_9888 = 0;
            self->d2_9894 = 2;
            self->d2_9890 = 1;
            self->d2_988b = 1;
        } else if (b != 'x' && c != 'x') {
            self->d2_9888 = 1;
            self->d2_9890 = 2;
            self->d2_9894 = 1;
            self->d2_9889 = 0;
            self->d2_988b = 0;
        } else {
            self->d2_9888 = 0;
            self->d2_9890 = 3;
            self->d2_9894 = 0;
        }
    } else if (n == 4) {
        if (begins(self, 4, a, b, c, d)) {
            self->d2_9890 = 4;
            self->d2_9894 = 0;
            self->d2_9888 = 1;
            self->d2_9889 = 1;
        } else if (begins(self, 3, b, c, d, 0)) {
            self->d2_9888 = 0;
            self->d2_9894 = 3;
            self->d2_9890 = 1;
            self->d2_988b = 1;
        } else if (begins(self, 2, c, d, 0, 0)) {
            self->d2_9889 = 0;
            self->d2_9890 = 2;
            self->d2_9894 = 2;
            self->d2_9888 = 1;
            self->d2_988b = 1;
        } else {
            self->d2_9888 = 1;
            self->d2_9890 = d == 'x' ? 2 : 3;
            self->d2_9894 = d == 'x' ? 2 : 1;
            self->d2_9889 = 0;
            self->d2_988b = 0;
        }
    }
}

/* A cluster begins.  At the end of a word all of it is the last syllable's, and
 * at the start the first's. */
/* @0x10013630 */
void TV_THISCALL Cluster_Begin(Engine *self)
{
    self->d2_988a = 1;
    if (self->d2_left == 0) {
        self->d2_9890 = Stage2_Consonants(self);
        if (self->d2_9890 > 1) {
            self->d2_9888 = 1;
            self->d2_9889 = 0;
        } else {
            self->d2_9888 = 0;
        }
    } else if (self->d2_syl == self->d2_left) {
        self->d2_9890 = Stage2_Consonants(self);
        if (self->d2_9890 > 1) {
            self->d2_9888 = 1;
            self->d2_9889 = 1;
        } else {
            self->d2_9888 = 0;
        }
    } else if (self->d2_9894 == 0) {
        self->d2_9894 = Stage2_Consonants(self);
        Cluster_Divide(self);
    } else {
        self->d2_9890 = self->d2_9894;
        self->d2_9894 = 0;
        self->d2_9888 = self->d2_988b;
        self->d2_9889 = self->d2_988b;
    }
}

/* ---- one consonant --------------------------------------------------------- */

/* after a vowel */
/* @0x100136f0 */
void TV_THISCALL Length_AfterVowel(Engine *self, uint8_t p)
{
    switch (p) {
    case 'A': case 'a': case 'o': case 'q':
        self->d2_pct -= 7;
        break;
    case 'I': case 'U': case 'u':
        self->d2_pct += 7;
        break;
    case 'b': case 'c':
        self->d2_pct -= 0x19;
        break;
    case 'd': case 'i':
        self->d2_pct -= 0x13;
        break;
    default:
        break;
    }
}

/* one that ends a syllable */
/* @0x100137a0 */
void TV_THISCALL Length_Coda(Engine *self, uint8_t a, uint8_t p)
{
    int nasal = (F0(p) & 0x10) || (F180(p) & 0x20);

    switch (a) {
    case 'B': case 'D': case 'G':
        self->d2_len = PCT(self->d2_len, 78);
        Length_AfterVowel(self, p);
        break;
    case 'C': case 'K': case 'P': case 'S': case 'T': case 'x':
        self->d2_len = PCT(self->d2_len, 87);
        Length_AfterVowel(self, p);
        break;
    case 'F':
        self->d2_len = PCT(self->d2_len, 87);
        break;
    case 'J':
        self->d2_len = PCT(self->d2_len, 78);
        if (nasal)
            self->d2_pct -= 0xa;
        break;
    case 'L':
        self->d2_len = PCT(self->d2_len, 118);
        Length_AfterVowel(self, p);
        break;
    case 'M': case 'N': case 'n': case '~':
        self->d2_len = PCT(self->d2_len, 97);
        break;
    case 'R':
        self->d2_len = PCT(self->d2_len, 68);
        break;
    case 'V': case 'Z':
        self->d2_len = PCT(self->d2_len, 78);
        if (nasal)
            self->d2_pct += 0xd;
        break;
    case 'W': case 'Y': case 'h':
        self->d2_len = PCT(self->d2_len, 91);
        break;
    default:
        break;
    }
}

/* one that begins a syllable, by the vowel */
/* @0x10013a10 */
void TV_THISCALL Length_Onset(Engine *self, uint8_t a, uint8_t q)
{
    uint8_t f = F200(q);

    switch (a) {
    case 'B': case 'C': case 'D': case 'F': case 'G': case 'J': case 'S':
    case 'V': case 'Z': case 'x':
        if (F0(q) & 0x10)
            self->d2_pct -= 0xa;
        else if (f & 0x40)
            self->d2_pct += 8;
        else if (f & 0x80)
            self->d2_pct -= 7;
        break;
    case 'K': case 'P': case 'T':
        if (F0(q) & 0x10)
            self->d2_pct -= 0xa;
        else if (f & 0x40)
            self->d2_pct += (F180(q) & 0x20) ? 0x19 : -0xd;
        else if (f & 0x80)
            self->d2_pct -= 7;
        break;
    case 'M': case 'N': case 'n': case '~':
        if (F0(q) & 0x10)
            self->d2_pct += 0xa;
        else if (f & 0x40)
            self->d2_pct += 8;
        else if (f & 0x80)
            self->d2_pct -= 7;
        break;
    default:
        break;
    }
}

/* the first of a cluster that begins a syllable */
/* @0x10013ba0 */
void TV_THISCALL Length_OnsetFirst(Engine *self, int32_t n)
{
    uint8_t b = self->d2_n1v;

    switch (self->d2_val) {
    case 'B':
        if (n == 2)
            self->d2_pct += b == 'L' || b == 'R' ? -0x15 : 8;
        else
            self->d2_pct = PCT(self->d2_pct - 0x15, 83);
        break;
    case 'D':
        if (n == 2)
            self->d2_pct += b == 'R' ? -0x15 : 8;
        else
            self->d2_pct = PCT(self->d2_pct - 0x15, 51);
        break;
    case 'G':
        if (n == 2)
            self->d2_pct += b == 'W' ? 8 : -0x15;
        else
            self->d2_pct = PCT(self->d2_pct - 0x15, 51);
        break;
    case 'J': case 'V':
        self->d2_pct -= 0xc;
        break;
    case 'K':
        if (n == 2)
            self->d2_pct -= 0x10;
        else if (n == 3 && b == 'x')
            self->d2_pct += self->d2_n2v == 'M' ? 0x14 : -0x10;
        else
            self->d2_pct = PCT(self->d2_pct - 0x10, 51);
        break;
    case 'L': case 'R':
        self->d2_pct += b == 'h' ? 8 : -8;
        break;
    case 'N':
        if (b != 'Y')
            self->d2_pct -= 0x16;
        break;
    case 'P':
        if (b == 'R') {
            self->d2_pct -= 0x10;
            if (n == 3)
                self->d2_pct = PCT(self->d2_pct, 83);
        } else if (b != 'x') {
            self->d2_pct -= 0x27;
        } else {
            self->d2_pct -= 0x10;
            if (n == 4)
                self->d2_pct = PCT(self->d2_pct, 83);
        }
        break;
    case 'S':
        if (b != 'x') {
            self->d2_pct -= 0xf;
            if (n == 4)
                self->d2_pct = PCT(self->d2_pct, 60);
        }
        break;
    case 'T':
        self->d2_pct -= b == 'S' ? 0x27 : 0x10;
        break;
    default:
        break;
    }
}

/* the others of one; `left` is how many there are from here on and `n` in all */
/* @0x10013e80 */
void TV_THISCALL Length_OnsetRest(Engine *self, int32_t left, int32_t n)
{
    uint8_t p = self->d2_p1v, b = self->d2_n1v;

    switch (self->d2_val) {
    case 'F': case 'K': case 'N': case 'P': case 'T': case 'V':
        self->d2_dur = 0x4a;
        break;
    case 'L':
        if (left == 1) {
            if (p == 'x')
                self->d2_dur = 0x37;
            else
                self->d2_pct -= 0x10;
        } else if (p == 'G') {
            self->d2_pct = PCT(self->d2_pct - 0x10, 84);
        } else {
            self->d2_len = 0x37;
            self->d2_pct = 0x54;
        }
        break;
    case 'M':
        if (self->d2_p2v == 'K')
            self->d2_pct -= 0x14;
        else
            self->d2_dur = 0x4a;
        break;
    case 'R':
        if (!(F0(p) & 4)) {
            /* after one without a voice it has none either */
            self->stage_ctx[2].ctl->value = 'r';
            if (F0(p) & 0x20) {
                self->d2_pct += 5;
                if (left == 1) {
                    if (n == 3)
                        self->d2_pct = PCT(self->d2_pct, 40);
                } else {
                    self->d2_pct = PCT(self->d2_pct, 79);
                }
            } else {
                self->d2_pct -= 0x19;
                if (left != 1)
                    self->d2_pct = PCT(self->d2_pct, 79);
            }
        } else if (left != 1) {
            self->d2_pct = PCT(self->d2_pct, 79);
        }
        break;
    case 'S':
        self->d2_pct -= 0x14;
        break;
    case 'W': case 'h':
        if (p == 'x') {
            self->d2_dur = 0x4a;
        } else if (p == 'R' || p == 'r') {
            if (n == 3 && (F0(self->d2_p2v) & 0x20))
                self->d2_pct = PCT(self->d2_pct, 39);
        } else if (p == 'L') {
            self->d2_pct += 0xa;
            if (n != 2)
                self->d2_pct = PCT(self->d2_pct, 52);
        } else if (!(F100(p) & 0x10)) {
            self->d2_pct -= 6;
        }
        break;
    case 'Y':
        if (p == 'x')
            self->d2_dur = 0x4a;
        else if (p == 'L')
            self->d2_pct += 0xa;
        else if (p != 'R')
            self->d2_pct -= 6;
        break;
    case 'x':
        if (p == 'P') {
            if (b == 'L') {
                self->d2_pct += 0xe;
                if (n == 4 && left == 1)
                    self->d2_pct -= 0x18;
            } else {
                self->d2_pct += (F180(b) & 0x40) ? 0x33 : -0x28;
            }
        } else if (p == 'K') {
            if (b == 'L') {
                self->d2_pct += 0x42;
            } else if (F180(b) & 0x40) {
                self->d2_pct += 0x67;
                if (n == 4)
                    self->d2_pct -= 0x18;
            } else if (left == 1) {
                self->d2_pct += 0xd;
            } else {
                self->d2_len = 0;
                self->d2_pct += 0x16;
            }
        } else if (p == 'T') {
            self->d2_pct += left == 1 ? -9 : 0x52;
        } else if (F0(p) & 0x40) {
            self->d2_len = 0x13;
            if (F180(b) & 0x40)
                self->d2_pct += 0x40;
        }
        break;
    default:
        break;
    }
}

/* the first of a cluster that ends one */
/* @0x100142f0 */
void TV_THISCALL Length_CodaFirst(Engine *self)
{
    uint8_t b = self->d2_n1v;

    switch (self->d2_val) {
    case 'B': case 'G':
        self->d2_pct -= b == 'R' ? 0x18 : 0xc;
        break;
    case 'D':
        if (b == 'R')
            self->d2_pct -= 0x18;
        else
            self->d2_dur = 0x46;
        break;
    case 'F':
        self->d2_pct -= b == 'x' ? 0xc : b == 'R' ? 0x18 : 0x1e;
        break;
    case 'K':
        if (b == 'x')
            self->d2_pct -= 0xc;
        else if (b == 'T')
            self->d2_pct -= 0x10;
        else if (b == 'R')
            self->d2_pct -= 0x18;
        else
            self->d2_dur = 0x46;
        break;
    case 'L':
        self->d2_pct -= 0x13;
        break;
    case 'P':
        if (b == 'x')
            self->d2_pct -= 0xc;
        else if (b == 'T')
            self->d2_pct -= 0x10;
        else
            self->d2_dur = 0x46;
        break;
    case 'R':
        if (!(F0(b) & 4))
            self->stage_ctx[2].ctl->value = 'r';
        if (F0(b) & 0x20)
            self->d2_pct -= 6;
        break;
    case 'S':
        self->d2_pct -= b == 'x' ? 0xc : 0x1e;
        break;
    case 'T':
        if (b == 'x')
            self->d2_pct -= 0xc;
        else if (b == 'R')
            self->d2_pct -= 0x18;
        else
            self->d2_dur = 0x46;
        break;
    case 'V':
        self->d2_pct -= 0x18;
        break;
    default:
        break;
    }
}

/* and the others of it */
/* @0x100144c0 */
void TV_THISCALL Length_CodaRest(Engine *self, int32_t n)
{
    uint8_t p = self->d2_p1v, b = self->d2_n1v;

    switch (self->d2_val) {
    case 'B': case 'D': case 'G':
        self->d2_pct -= 0x17;
        if (n == 3)
            self->d2_pct = PCT(self->d2_pct, 54);
        break;
    case 'C':
        self->d2_pct -= p == 'r' ? 8 : 0xd;
        break;
    case 'F': case 'V':
        self->d2_pct -= 8;
        break;
    case 'J':
        self->d2_pct += p == 'R' ? -8 : 0xf;
        break;
    case 'K':
        if (p == 'S')
            self->d2_pct -= 0x1f;
        else if (n == 4)
            self->d2_pct = PCT(self->d2_pct, 54);
        else
            self->d2_pct -= 0x17;
        break;
    case 'L': case 'M': case 'N':
        if (p == 'R' || p == 'L')
            self->d2_pct -= 0x17;
        else
            self->d2_dur = 0x48;
        break;
    case 'P':
        self->d2_pct -= p == 'S' ? 0x1f : 0x17;
        break;
    case 'R':
        if (p == 'L') {
            self->d2_pct -= 0x17;
        } else {
            self->d2_dur = 0x48;
            if (!(F0(p) & 4))
                self->stage_ctx[2].ctl->value = 'r';
        }
        break;
    case 'S':
        if (F0(p) & 0x20) {
            self->d2_pct -= 0xd;
            if (b == 'T')
                self->d2_pct = PCT(self->d2_pct, 38);
            else if (n == 3)
                self->d2_pct -= 0x14;
        } else {
            self->d2_pct -= 8;
        }
        break;
    case 'T':
        if (F180(p) & 0x10) {
            self->d2_pct -= 0x17;
            if (n == 3 && b == 'R')
                self->d2_pct = PCT(self->d2_pct, 54);
        } else {
            self->d2_pct -= 0x1f;
            if (n >= 3 && b == 'R')
                self->d2_pct = PCT(self->d2_pct, 54);
        }
        break;
    case 'x':
        self->d2_dur = 0x14;
        break;
    default:
        break;
    }
}

/* @0x100147b0 */
void TV_THISCALL Length_Consonant(Engine *self)
{
    uint8_t a = self->d2_val, b = self->d2_n1v, c = self->d2_n2v;

    if (self->d2_8af8 != 0 && (self->d2_9888 == 0 || self->d2_9889 != 0)) {
        if ((F100(b) & 2) || (b == 'x' && (F100(c) & 2)))
            Length_Onset(self, a, b == 'x' ? c : b);
    } else {
        Length_Coda(self, a, self->d2_p1v);
    }
    if (self->d2_9888 != 1)
        return;
    if (self->d2_9889 == 1) {
        if (self->d2_988a == 1)
            Length_OnsetFirst(self, self->d2_9898);
        else
            Length_OnsetRest(self, self->d2_9890, self->d2_9898);
    } else if (self->d2_988a == 1) {
        Length_CodaFirst(self);
    } else {
        Length_CodaRest(self, self->d2_9898);
    }
}

/* ---- one vowel ------------------------------------------------------------- */

/* @0x100148a0 */
void TV_THISCALL Length_Vowel(Engine *self)
{
    uint8_t a = self->d2_val, b = self->d2_n1v, c = self->d2_n2v, p = self->d2_p1v;
    int open = (F200(a) & 0x80) != 0, close = (F200(a) & 0x40) != 0;

    if (self->d2_8af8 == 1 && self->d2_8b00 > 0)
        self->d2_pct += 0x34;
    if (!(F0(b) & 0x80) || (F100(b) & 2)) {
        self->d2_len = 0xa3;
        return;
    }
    if (F0(p) & 0x80) {
        if (p == 'x') {
            if (F0(self->d2_p2v) & 0x20)
                self->d2_pct += close ? 0x21 : 0x10;
        } else if (F0(p) & 0x20) {
            self->d2_pct += close ? 0x21 : 0x10;
        }
    }
    if (F0(a) & 0x10) {
        if ((F0(b) & 0x20) && !(F0(b) & 4))
            return;
        if (!(F0(c) & 0x80) || c == ' ')
            self->d2_pct += 0x16;
        return;
    }
    if (open)
        self->d2_pct += 0x2d;
    else if (!close)
        self->d2_pct += 0x15;
    if (self->d2_acc == 0)
        return;
    switch (b) {
    case 'C': case 'F': case 'S': case 'r':
        self->d2_pct += open ? 2 : 0xf;
        break;
    case 'J': case 'V': case 'Z':
        self->d2_pct += 0x7c;
        break;
    case 'K': case 'P': case 'T': case 'x':
        if (open)
            self->d2_pct -= 0xd;
        break;
    case 'L':
        self->d2_pct += (F0(c) & 0x80) && !(F0(c) & 4) ? 0x1b : 0x27;
        break;
    case 'M': case 'N': case 'n': case '~':
        self->d2_pct += 0x1b;
        break;
    case 'R':
        if (!(F0(c) & 0x80) || (F100(c) & 2))
            self->d2_pct += 0x54;
        else if (F0(c) & 4)
            self->d2_pct += open ? 0x31 : 0x24;
        break;
    case 'W': case 'Y': case 'h':
        if (open && (!(F0(c) & 0x80) || (F0(c) & 4)))
            self->d2_pct += 0x34;
        break;
    default:
        self->d2_pct += 0x27;
        break;
    }
}

/* ---- the whole ------------------------------------------------------------- */

/* Move a number of 64ths toward what it is of a fixed length. */
/* @0x10014b60 */
void TV_THISCALL Length_Toward(Engine *self, int32_t k, int32_t len, int32_t *pct)
{
    int32_t to;

    (void)self;
    if (len == 0)               /* the original divides by it */
        return;
    to = 0x1400 / len;
    *pct = PCT(*pct - to, k) + to;
}

/* By the place in the word, and whether it is accented. */
/* @0x10014b90 */
void TV_THISCALL Length_Place(Engine *self)
{
    int coda = self->d2_9888 != 0 && self->d2_9889 == 0;

    if (self->d2_acc == 0) {
        self->d2_pct = PCT(self->d2_pct, (F100(self->d2_val) & 0x10) ? 54 : 37);
    } else {
        switch (self->d2_val) {
        case '@': case 'A': case 'E': case 'I': case 'O': case 'Q': case 'U':
        case 'a': case 'e': case 'o': case 'q': case 'u': case 'w':
            Length_Toward(self, 0x1a, self->d2_len, &self->d2_pct);
            if (self->d2_syl == 1) {
                if (self->d2_8af8 > 1)
                    Length_Toward(self, 0x33, self->d2_len, &self->d2_pct);
            } else if (self->d2_left > 1) {
                Length_Toward(self, 0x10, self->d2_len, &self->d2_pct);
            }
            break;
        case 'b': case 'c': case 'd': case 'i':
            Length_Toward(self, 0x1a, self->d2_len, &self->d2_pct);
            if (self->d2_syl == 1)
                Length_Toward(self, 0x33, self->d2_len, &self->d2_pct);
            else if (self->d2_left > 1)
                Length_Toward(self, 0x1a, self->d2_len, &self->d2_pct);
            break;
        case 'B': case 'C': case 'D': case 'F': case 'G': case 'J': case 'K':
        case 'L': case 'M': case 'N': case 'P': case 'R': case 'S': case 'T':
        case 'V': case 'W': case 'Y': case 'Z': case 'h': case 'n': case 'r':
        case '~':
            if (self->d2_syl == 1) {
                Length_Toward(self, self->d2_988c != 0 ? 0x30 : 0x1a,
                              self->d2_len, &self->d2_pct);
                break;
            }
            Length_Toward(self, 0x1a, self->d2_len, &self->d2_pct);
            if (self->d2_left > 1)
                self->d2_pct = PCT(self->d2_pct, coda ? 38 : 51);
            else if (self->d2_left == 1 && coda)
                self->d2_pct = PCT(self->d2_pct, 38);
            break;
        case 'x':
            if (F0(self->d2_p1v) & 0x20)
                self->d2_pct = PCT(self->d2_pct, 48);
            else if (self->d2_left > 1)
                self->d2_pct = PCT(self->d2_pct, coda ? 38 : 51);
            else if (self->d2_left == 1 && coda)
                self->d2_pct = PCT(self->d2_pct, 38);
            break;
        default:
            break;
        }
    }
    if (self->d2_pct < 0)
        self->d2_pct = 0;
    self->d2_dur = PCT(self->d2_len, self->d2_pct);
}

static int is_vowel(uint8_t v)
{
    return v != 0 && strchr("AEIOQUabcdeioqu", v) != NULL;
}

/* By the speed, and the place in the phrase. */
/* @0x10014f20 */
void TV_THISCALL Length_Phrase(Engine *self)
{
    uint8_t a = self->d2_val, b = self->d2_n1v, p = self->d2_p1v;
    int32_t d;

    self->d2_dur = (int32_t)(rate_pct(self->stage_ctx[2].rate_index) *
                             (uint32_t)self->d2_dur / 100u);
    d = self->d2_dur;
    if (a != ' ') {
        int last = 0;

        if (self->d2_8af8 == 0 || (self->d2_8af8 == 1 && (F0(a) & 1)) ||
            self->d2_8b0d != 0) {
            last = 1;
        } else if (self->d2_8b0c != 0 &&
                   (self->d2_left == 0 ||
                    (self->d2_left == 1 && (F0(a) & 1)))) {
            if (is_vowel(a)) {
                d = PCT(d, 83);
            } else if ((F100(p) & 2) && !(F0(b) & 0x80)) {
                if (a != 0 && strchr("BDGKPT", a) != NULL)
                    d = PCT(d, 111);
                else if (a != 0 && strchr("CFJLMNRSVWYZhnrx~", a) != NULL)
                    d = PCT(d, 83);
            }
        }
        if (last && !(F80(a) & 0x10))
            d = PCT(d, (F0(b) & 0x80) ? 80 : 100);
    }
    if (a == '@') {
        if (d < 0x2d)
            d = 0x2d;
    } else if (is_vowel(a)) {
        if (self->d2_988c == 0 && p == 'x' && self->d2_p1 != NULL)
            d -= (int32_t)self->d2_p1->arg * 10;
        if (d < 0x2d)
            d = 0x2d;
    } else if (a == 'W' || a == 'Y' || a == 'h') {
        if (self->d2_988c == 0 && !(F100(p) & 2))
            d = PCT(d, 45);
    }
    if (self->d2_8b06 != 0)
        d = PCT(self->d2_8b08 + 0x40, d);
    self->d2_dur = (d + 9) / 10;
}

/* @0x100152b0 */
void TV_THISCALL Stage2_Length(Engine *self)
{
    uint32_t at = (uint32_t)((int32_t)(int8_t)self->d2_val - 0x40);
    Node *n;

    if (self->d2_8afc < 6) {
        self->d2_8b06 = 1;
        self->d2_8b08 = (6 - self->d2_8afc) * 4;
    } else {
        self->d2_8b06 = 0;
        self->d2_8b08 = 0;
    }
    self->d2_pct = 0x40;
    /* the original reads outside the table for what is not a phoneme */
    self->d2_len = at <= 0x3e ? self->d2_base[at] : 0;
    self->d2_dur = 0;
    if (self->d2_val == '@' || self->d2_val == 'w') {
        self->d2_dur = self->d2_len;
    } else if (is_vowel(self->d2_val)) {
        Length_Vowel(self);
    } else if (self->d2_val != 0 &&
               strchr("BCDFGJKLMNPRSTVWYZhnrx~", self->d2_val) != NULL) {
        if (self->d2_9890 == 0) {
            Cluster_Begin(self);
            if (self->d2_9888 != 0)
                self->d2_9898 = self->d2_9890;
        }
        Length_Consonant(self);
        self->d2_988a = 0;
        if (self->d2_9890 > 0)
            self->d2_9890--;
    }
    if (self->d2_dur == 0)
        Length_Place(self);
    Length_Phrase(self);

    n = self->d2_cur;
    if (self->d2_val == 'R') {
        if (self->d2_p1 == NULL || !(F0(self->d2_p1->value) & 8))
            n->arg = (uint32_t)(self->d2_dur + 1);
        else
            n->arg = (uint32_t)(self->d2_dur > 5 ? self->d2_dur - 3 : 3);
    } else if (self->d2_val == 'w' && (F0(n->prev->value) & 0x20)) {
        n->arg = (uint32_t)(self->d2_dur + 3);
    } else {
        n->arg = (uint32_t)self->d2_dur;
    }
    if (self->d2_val == 'B' && n->prev->value == '&' && n->next->value == 'o')
        n->arg = (uint32_t)(int32_t)(self->d2_dur * g_begin_bo);
    if (n->arg <= 3u)
        n->arg = 3;
    n->arg = rate_scale(self->stage_ctx[2].rate_index, n->arg);
}
