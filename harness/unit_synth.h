/*
 * The Synth_Generate suite, shared by every engine's unit harness.
 *
 * The synthesiser is the one part of TruVoice that is the same design in every
 * engine -- the same forty coefficients, the same output block, the same
 * tables -- so one test drives all of them.  Each harness says where its own
 * original lives and includes this:
 *
 *     #define UNIT_SYNTH_ORIG 0x10009bf0
 *     #include "unit_synth.h"
 *
 * It needs Engine, g_a, g_b and alloc_engines() from the file that includes
 * it, and defines unit_synth().  Field offsets come from the struct, so the
 * same text is right for a layout that puts the output block somewhere else.
 */
#include <stddef.h>

/* ---- the frame generator ---------------------------------------------------
 *
 * Synth_Generate is a leaf with a clean interface: it is handed the engine,
 * a sample rate and the forty filter coefficients, and everything it does is
 * visible afterwards in the output block and in the samples it appends to
 * out_buf.  That makes it the one big function that can be driven directly
 * rather than through the corpus, which matters because 4 KB of fixed point
 * needs a test that says *where* it went wrong, not just that it did.
 *
 * So this reports the first sample that differs and every byte range of the
 * object that differs, named where the field is known.  Both engines get
 * their own output buffer; everything else about them is identical.
 *
 * The coefficients start from the 11 kHz filter table, which is real data,
 * with the handful of entries that are not filter taps set to sane values:
 * coef[19] is the number of samples to generate, coef[30] and coef[31] are
 * the two pitch periods, and coef[0] is a control word whose low five bits
 * index a table.  Feeding those junk makes the original loop for a very long
 * time or index off the end, which tests nothing.
 */
typedef void(TV_THISCALL * gen_t)(Engine *, uint16_t, const int16_t *);

static const struct { const char *name; size_t off, len; } SYNTH_FIELDS[] = {
    {"synth_hold", offsetof(Engine, synth_hold), 1},
    {"synth_19ad", offsetof(Engine, synth_19ad), 1},
    {"synth_19ae", offsetof(Engine, synth_19ae), 1},
    {"filt_coef", offsetof(Engine, filt_coef), 80},
    {"o_2076", offsetof(Engine, o_2076), 2},
    {"o_2078", offsetof(Engine, o_2078), 2},
    {"o_207a", offsetof(Engine, o_207a), 2},
    {"o_207c", offsetof(Engine, o_207c), 2},
    {"o_207e", offsetof(Engine, o_207e), 2},
    {"o_2080", offsetof(Engine, o_2080), 2},
    {"o_2082", offsetof(Engine, o_2082), 2},
    {"o_2086", offsetof(Engine, o_2086), 2},
    {"o_2088", offsetof(Engine, o_2088), 2},
    {"o_208a", offsetof(Engine, o_208a), 2},
    {"o_208c", offsetof(Engine, o_208c), 2},
    {"o_208e", offsetof(Engine, o_208e), 2},
    {"o_rate_div100", offsetof(Engine, o_rate_div100), 2},
    {"o_2092[]", offsetof(Engine, o_2092), 22},
    {"o_20a8", offsetof(Engine, o_20a8), 2},
    {"o_20aa", offsetof(Engine, o_20aa), 2},
    {"o_20ac", offsetof(Engine, o_20ac), 2},
    {"o_20ae[]", offsetof(Engine, o_20ae), 44},
    {"o_20dc", offsetof(Engine, o_20dc), 4},
    {"o_20e0", offsetof(Engine, o_20e0), 4},
    {"o_20e4", offsetof(Engine, o_20e4), 4},
    {"out_count", offsetof(Engine, out_count), 4},
};

static const char *synth_field(size_t off)
{
    size_t i;
    for (i = 0; i < sizeof SYNTH_FIELDS / sizeof SYNTH_FIELDS[0]; i++)
        if (off >= SYNTH_FIELDS[i].off &&
            off < SYNTH_FIELDS[i].off + SYNTH_FIELDS[i].len)
            return SYNTH_FIELDS[i].name;
    return "?";
}

/* A plausible coefficient set: the 11 kHz filter table, with the control
 * words set to something the generator can actually run on. */
static void synth_seed(Engine *e, int16_t *coef, int variant)
{
    static const int16_t BASE[40] = {
        0, 0, -24759, 20770, -24550, 28898, -19553, 27618, 0, 0,
        0, 0, 31521, 30905, 0, 0, 0, 17368, 0, 8192,
        0, 27691, 0, 25148, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 30905, 0, 0, 0, 11354, 0, 0,
    };
    int i;

    /* The real table is one shape; a spread of them is what actually
     * exercises the saturation, so every other variant gets pseudo-random
     * taps instead.  Only the control words are held sane. */
    memcpy(coef, BASE, sizeof BASE);
    if (variant & 0x80) {
        uint32_t rng = (uint32_t)variant * 1103515245u + 12345u;
        for (i = 2; i < 40; i++) {
            rng = rng * 1103515245u + 12345u;
            coef[i] = (int16_t)(rng >> 16);
        }
    }
    coef[0] = (int16_t)((variant & 0x1f) | ((variant & 0x20) ? 0x80 : 0));
    coef[1] = (int16_t)(0x2000 + variant * 91);
    coef[16] = (int16_t)(0x1000 + variant * 37);
    coef[17] = (int16_t)(0x4000 - variant * 53);
    coef[19] = 8192;                    /* a filter tap, not a count */
    coef[30] = (int16_t)(60 + (variant % 9) * 3);
    coef[31] = (int16_t)(90 + variant * 5);
    coef[36] = (int16_t)(0x0800 + variant * 17);
    for (i = 0; i < 40; i++)
        e->filt_coef[i] = coef[i];
    /* a deterministic starting state for the delay lines */
    for (i = 0; i < 22; i++)
        e->o_20ae[i] = (int16_t)(variant * 131 + i * 17);
    for (i = 0; i < 11; i++)
        e->o_2092[i] = (int16_t)(variant * 71 + i * 13);
    /* These five decide which arm of the excitation runs, so they are
     * spread combinatorially rather than linearly: the state machine in
     * o_207a, whether a pulse starts this sample, whether the phase
     * accumulator wraps, and which of the two pulse shapes is used. */
    e->o_2076 = (int16_t)((variant >> 3) & 3);
    e->o_2078 = (int16_t)(variant % 5);
    e->o_207a = (int16_t)(variant & 3);
    if ((variant >> 2) & 1)
        coef[30] = 0;
    if ((variant >> 5) & 1)
        e->o_2080 = 0x4000;
    e->o_207c = (int16_t)(variant * 29);
    e->o_207e = (int16_t)(0x0400 + variant * 11);
    e->o_2080 = (int16_t)(variant * 3);
    e->o_2082 = (int16_t)(((variant >> 6) % 3) - 1);
    e->o_2086 = (int16_t)(variant * 5);
    e->o_2088 = (uint16_t)(0x5a5a + variant * 37);  /* the noise carried in */
    e->o_208a = (int16_t)(0x1234 + variant);
    e->o_208c = (int16_t)(variant * 7);
    e->o_20a8 = (int16_t)(variant * 11);
    e->o_20aa = (int16_t)(variant * 13);
    e->o_20ac = (int16_t)(variant * 19);
    e->o_20dc = 0x1000 + variant;
    e->o_20e0 = ((variant >> 4) & 1) ? 0xfff00 : variant * 2048;
    e->o_20e4 = 0x2000 + variant;
}

static int synth_compare(const char *what, Engine *A, Engine *B,
                         const int16_t *ba, const int16_t *bb, int shown)
{
    size_t off;
    int diffs = 0, samples = (int)(A->out_count / 2);
    int i;

    if (A->out_count != B->out_count) {
        fprintf(stderr, "  %s: out_count %u/%u\n", what,
                (unsigned)A->out_count, (unsigned)B->out_count);
        diffs++;
    }
    for (i = 0; i < samples && i < 0x800; i++)
        if (ba[i] != bb[i]) {
            fprintf(stderr, "  %s: sample %d is %d, ours %d\n",
                    what, i, ba[i], bb[i]);
            diffs++;
            break;
        }
    {
        void *pa = A->out_buf, *pb = B->out_buf;
        A->out_buf = NULL;
        B->out_buf = NULL;
        for (off = 0; off < sizeof *A && diffs < shown; off++)
            if (((const uint8_t *)A)[off] != ((const uint8_t *)B)[off]) {
                size_t start = off;
                while (off < sizeof *A &&
                       ((const uint8_t *)A)[off] != ((const uint8_t *)B)[off])
                    off++;
                fprintf(stderr, "  %s: 0x%04x..0x%04x differs (%s)",
                        what, (unsigned)start, (unsigned)off,
                        synth_field(start));
                if ((start & 1) == 0)
                    fprintf(stderr, "  %d vs ours %d",
                            *(const int16_t *)((const uint8_t *)A + start),
                            *(const int16_t *)((const uint8_t *)B + start));
                fprintf(stderr, "\n");
                diffs++;
            }
        A->out_buf = (uint8_t *)pa;
        B->out_buf = (uint8_t *)pb;
    }
    return diffs;
}

static int unit_synth(void)
{
    gen_t orig = (gen_t)(uintptr_t)UNIT_SYNTH_ORIG;
    static const uint16_t RATES[] = {8000, 11025};
    int16_t *ba, *bb, ca[40], cb[40];
    int v, r, bad = 0, n = 0;
    char label[64];

    if (alloc_engines())
        return 2;
    ba = (int16_t *)VirtualAlloc(NULL, 0x4000, MEM_RESERVE | MEM_COMMIT,
                                 PAGE_READWRITE);
    bb = (int16_t *)VirtualAlloc(NULL, 0x4000, MEM_RESERVE | MEM_COMMIT,
                                 PAGE_READWRITE);
    if (ba == NULL || bb == NULL)
        return 2;

    for (v = 0; v < 256; v++)
        for (r = 0; r < 2; r++) {
            memset(g_a, 0, sizeof *g_a);
            memset(g_b, 0, sizeof *g_b);
            synth_seed(g_a, ca, v);
            synth_seed(g_b, cb, v);
            memset(ba, 0x5a, 0x4000);
            memset(bb, 0x5a, 0x4000);
            g_a->out_buf = (uint8_t *)ba;
            g_b->out_buf = (uint8_t *)bb;
            g_a->out_count = g_b->out_count = 0;
            g_a->sample_rate = g_b->sample_rate = RATES[r];
            /* the sample count for one frame: Output_Reset's rate/100 */
            g_a->o_rate_div100 = g_b->o_rate_div100 = (int16_t)(RATES[r] / 100);
            orig(g_a, RATES[r], g_a->filt_coef);
            Synth_Generate(g_b, RATES[r], g_b->filt_coef);
            n++;
            {
                void *pa = g_a->out_buf, *pb = g_b->out_buf;
                int differ;
                g_a->out_buf = NULL;
                g_b->out_buf = NULL;
                differ = memcmp(ba, bb, 0x4000) != 0 ||
                         memcmp(g_a, g_b, sizeof *g_a) != 0;
                g_a->out_buf = (uint8_t *)pa;
                g_b->out_buf = (uint8_t *)pb;
                if (differ) {
                    if (bad < 3) {
                        sprintf(label, "Synth_Generate(v=%d, %u Hz)", v,
                                (unsigned)RATES[r]);
                        synth_compare(label, g_a, g_b, ba, bb, 6);
                    }
                    bad++;
                }
            }
        }

    /* A run of frames rather than one.
     *
     * Everything above seeds the state fresh and calls once, which cannot
     * see a field that is carried from frame to frame wrongly -- the pitch
     * counters o_2076/o_2078, the phase accumulator o_20e0, the noise in
     * o_2088, the o_207a state machine.  A real utterance is thousands of
     * consecutive calls, so this walks both engines through a long run with
     * the coefficients changing under them and stops at the first frame
     * whose state or output diverges.
     */
    for (v = 0; v < 24; v++) {
        int frame;
        memset(g_a, 0, sizeof *g_a);
        memset(g_b, 0, sizeof *g_b);
        synth_seed(g_a, ca, v * 11);
        synth_seed(g_b, cb, v * 11);
        g_a->sample_rate = g_b->sample_rate = (v & 1) ? 11025 : 8000;
        g_a->o_rate_div100 = g_b->o_rate_div100 =
            (int16_t)(g_a->sample_rate / 100);
        n++;
        for (frame = 0; frame < 400; frame++) {
            int differ;
            void *pa, *pb;
            /* new coefficients each frame, as Prosody_Build would give */
            {
                uint32_t rng = (uint32_t)(v * 7919 + frame * 104729 + 1);
                int i;
                for (i = 2; i < 40; i++) {
                    rng = rng * 1103515245u + 12345u;
                    ca[i] = cb[i] = (int16_t)(rng >> 16);
                }
                /* the control word and the period are held plausible so the
                 * pitch machine runs rather than sitting in one arm */
                ca[0] = cb[0] = (int16_t)(frame % 0x1f);
                ca[1] = cb[1] = (int16_t)(0x2000 + frame * 13);
                ca[19] = cb[19] = 8192;
                ca[30] = cb[30] = (int16_t)(40 + (frame % 17) * 7);
                ca[31] = cb[31] = (int16_t)(50 + (frame % 23) * 5);
                memcpy(g_a->filt_coef, ca, sizeof ca);
                memcpy(g_b->filt_coef, cb, sizeof cb);
            }
            memset(ba, 0x5a, 0x4000);
            memset(bb, 0x5a, 0x4000);
            g_a->out_buf = (uint8_t *)ba;
            g_b->out_buf = (uint8_t *)bb;
            g_a->out_count = g_b->out_count = 0;
            orig(g_a, g_a->sample_rate, g_a->filt_coef);
            Synth_Generate(g_b, g_b->sample_rate, g_b->filt_coef);
            pa = g_a->out_buf;
            pb = g_b->out_buf;
            g_a->out_buf = NULL;
            g_b->out_buf = NULL;
            differ = memcmp(ba, bb, 0x4000) != 0 ||
                     memcmp(g_a, g_b, sizeof *g_a) != 0;
            g_a->out_buf = (uint8_t *)pa;
            g_b->out_buf = (uint8_t *)pb;
            if (differ) {
                if (bad < 3) {
                    sprintf(label, "Synth_Generate(chain v=%d, frame %d)",
                            v, frame);
                    synth_compare(label, g_a, g_b, ba, bb, 8);
                }
                bad++;
                break;
            }
        }
    }

    /* The harness's own control: the same call with one coefficient moved
     * has to be reported, or the comparison above is proving nothing. */
    {
        int caught;
        memset(g_a, 0, sizeof *g_a);
        memset(g_b, 0, sizeof *g_b);
        synth_seed(g_a, ca, 3);
        synth_seed(g_b, cb, 3);
        /* a whole-bit change, not a least-significant one: a +1 on a Q15
         * coefficient multiplied by a small excitation rounds away, which
         * the first version of this control did not survive. */
        {
            int q;
            for (q = 0; q < 22; q++)
                g_b->o_20ae[q] = (int16_t)(g_b->o_20ae[q] ^ 0x2000);
            for (q = 0; q < 11; q++)
                g_b->o_2092[q] = (int16_t)(g_b->o_2092[q] ^ 0x2000);
            g_b->filt_coef[17] = (int16_t)(g_b->filt_coef[17] ^ 0x1000);
        }
        memset(ba, 0x5a, 0x4000);
        memset(bb, 0x5a, 0x4000);
        g_a->out_buf = (uint8_t *)ba;
        g_b->out_buf = (uint8_t *)bb;
        g_a->out_count = g_b->out_count = 0;
        g_a->sample_rate = g_b->sample_rate = 11025;
        g_a->o_rate_div100 = g_b->o_rate_div100 = 110;
        orig(g_a, 11025, g_a->filt_coef);
        orig(g_b, 11025, g_b->filt_coef);
        caught = memcmp(ba, bb, 0x4000) != 0;
        n++;
        if (!caught) {
            fprintf(stderr, "  the synth harness does not see a changed "
                            "coefficient -- it is proving nothing\n");
            bad++;
        }
    }

    fprintf(stderr, "%-18s %d/%d identical\n", "Synth_Generate", n - bad, n);
    return bad != 0;
}
