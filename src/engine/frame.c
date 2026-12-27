/*
 * Building one synthesizer frame.
 *
 * Synth_Step calls this once per frame.  It reads the 22 parameter tracks at
 * the current position, applies the per-voice percentage adjustments, turns
 * the pitch into the two half-period counts (with a jitter LFSR), looks the
 * formant frequencies and bandwidths up in the sample-rate dependent
 * coefficient tables, and leaves the 40 int16s of Engine.filt_coef ready for
 * Synth_Generate.
 */
#include "engine.h"
#include "tv_custom.h"

/* Per-voice parameter adjustments: 15 int32s per voice. */
/* @0x100b5068 */ extern const int32_t g_voice_adjust[];
#include "tv_rate.h"
#include <math.h>
/* Jitter, shimmer and gain tables. */
/* @0x100b5648 */ extern const int32_t g_tab_5648[];
/* @0x100b56c8 */ extern const int32_t g_tab_56c8[];
/* @0x100b5688 */ extern const int32_t g_tab_5688[];
/* @0x100b57c8 */ extern const int32_t g_tab_57c8[];
/* @0x100b5848 */ extern const int32_t g_tab_5848[];
/* @0x100b5a78 */ extern const int32_t g_tab_5a78[];
/* @0x100b5af8 */ extern const int32_t g_tab_5af8[];
/* @0x10123a48 */ extern const int32_t g_tab_123a48[];
/* @0x101239bc */ extern const int32_t g_tab_1239bc[];
/* @0x10123b70 */ extern const int32_t g_tab_123b70[];
/* @0x10123d58 */ extern const int32_t g_tab_123d58[];
/* @0x10123818 */ extern const int32_t g_tab_123818[];
/* @0x101238ac */ extern const int32_t g_tab_1238ac[];
/* Flag bits per parameter index (shared with stage 0). */
/* @0x100f83a0 */ extern const uint32_t g_s0_flag_lo[16];

/*
 * OpenTV: the speed split's retiming, as SoftVoice does it.  The rate's time (src/tv_rate.h)
 * is not made by longer or shorter frames, which put the amplitudes, changed every frame,
 * out of step with the formants, taken once a pitch period, and step the pitch at slow
 * rates; the parameter tracks are read at a fractional position instead, `span` 4096ths
 * of a frame further on for each frame made, and every frame is a full hundredth of a
 * second.  Formants and bandwidths are interpolated; F0 only between two frames that have
 * one; voicing and the source bytes follow the nearer frame; when frames are passed over
 * (faster) the amplitudes are averaged in power over the frames each new one covers, so a
 * burst is kept; and a negative AF is written as 0.
 */

/* how far the tracks move for one frame, in 4096ths of a frame: 4096 is the original */
static int32_t rs_span(Engine *self)
{
    int32_t q;

    if (!tv_ext_fine)
        return TV_RATE_ONE;
    q = tv_rate_now(&tv_rate_curve, self->rate_st, self->stage_ctx[4].rate_index);
    if (q <= 0)
        return TV_RATE_ONE;
    return (int32_t)(((int64_t)TV_RATE_ONE * TV_RATE_ONE + q / 2) / q);
}

/* may frame trk_04 + k be read: written, and not past the last of the utterance */
static int rs_have(const Engine *self, int32_t k)
{
    int32_t at = self->trk_04 + k;

    if (at >= self->trk_0c)
        return 0;
    return self->trk_08 == -1 || at <= self->trk_08;
}

static int32_t rs_track(const Engine *self, int i, int32_t k)
{
    int32_t v = self->trk_buf[i][(self->trk_04 + k) & 0xff];

    if (i >= 13 && i <= 15 && v * 2 < 0x2d)  /* the floor Synth_Frame puts on these */
        v = 0x16;
    return v;
}

static void rs_resample(Engine *self, int32_t *p, int32_t span)
{
    int32_t f = self->rs_frac, k, i, last = 0;
    int32_t ka, kb, fr;
    int32_t a[22], b[22];
    const int32_t *near;

    while (last < 64 && rs_have(self, last + 1))
        last++;
    if (span < TV_RATE_ONE) {           /* slower: between this frame and the next */
        ka = 0;
        fr = f;
    } else {                            /* faster: at the middle of what this frame covers */
        int32_t c = f + span / 2;
        ka = c >> 12;
        fr = c & (TV_RATE_ONE - 1);
    }
    if (ka > last)
        ka = last, fr = 0;
    kb = ka + 1 > last ? ka : ka + 1;
    for (i = 0; i < 22; i++) {
        a[i] = rs_track(self, i, ka);
        b[i] = rs_track(self, i, kb);
    }
    near = fr < TV_RATE_ONE / 2 ? a : b;
    for (i = 9; i <= 16; i++)
        p[i] = a[i] + (((b[i] - a[i]) * fr + TV_RATE_ONE / 2) >> 12);
    p[17] = (a[17] > 0 && b[17] > 0) ? a[17] + (((b[17] - a[17]) * fr + TV_RATE_ONE / 2) >> 12)
                                     : near[17];
    for (i = 18; i < 22; i++)
        p[i] = near[i];
    if (span < TV_RATE_ONE) {
        for (i = 0; i <= 8; i++) {
            int32_t va = (int8_t)a[i], vb = (int8_t)b[i];

            p[i] = (va > 0 && vb > 0) ? va + (((vb - va) * fr + TV_RATE_ONE / 2) >> 12) : near[i];
        }
    } else {
        int32_t s1 = (f + span - 1) >> 12;

        if (s1 > last)
            s1 = last;
        for (i = 0; i <= 8; i++) {
            double sum = 0;
            int any = 0;

            for (k = 0; k <= s1; k++) {
                int32_t v = (int8_t)rs_track(self, i, k);

                if (i == 0 && near[0] == 0)
                    v = 0;
                if (v > 0) {
                    sum += pow(10.0, v / 10.0);
                    any = 1;
                }
            }
            p[i] = any ? (int32_t)floor(10.0 * log10(sum / (s1 + 1)) + 0.5) : near[i];
        }
    }
    if (p[1] >= 0x80)
        p[1] = 0;
}

/* the segment mark of the frame at trk_04, counted as Synth_Frame counts it */
static void rs_take_mark(Engine *self)
{
    int32_t pos = self->trk_04 & 0xff, k = pos >> 3, v = pos & 7;

    if ((uint32_t)self->trk_14[k] & g_s0_flag_lo[v]) {
        self->trk_34++;
        self->trk_14[k] = (uint8_t)(self->trk_14[k] & (uint8_t)~(uint8_t)g_s0_flag_lo[v]);
    }
    self->s3_1fbd[k] = (uint8_t)(self->s3_1fbd[k] & (uint8_t)~(uint8_t)g_s0_flag_lo[v]);
}

/* move the tracks on by one frame's span; frames passed over have their marks counted */
static void rs_advance(Engine *self, int32_t span)
{
    int32_t f = self->rs_frac + span, n = f >> 12, moved = 0;
    int32_t full = self->o_rate_div100;

    self->rs_frac = f & (TV_RATE_ONE - 1);
    while (n-- > 0) {
        if (!rs_have(self, 1) || self->trk_04 == self->trk_08) {
            if (moved == 0 && rs_have(self, 0) && self->trk_04 != self->trk_08 &&
                self->trk_04 < self->trk_0c) {
                self->trk_04++;         /* the writer is behind: move on as the original would */
                moved++;
            }
            self->rs_frac = 0;
            break;
        }
        if (moved > 0)
            rs_take_mark(self);
        self->trk_04++;
        moved++;
    }
    /* what has been voiced against frames of full length, for the positions of events */
    self->rate_st[TV_RATE_DRIFT] += full - full * moved;
}

/* @0x10025150 */
int32_t TV_STDCALL Synth_MulQ15(int32_t a, int32_t b)
{
    return (b * a) / 0x7fff;
}

/* @0x10025280 */
int32_t TV_STDCALL Synth_MulShr11(int32_t a, int32_t b)
{
    return (b * a) >> 11;
}

/* Returns the product at Q12 and leaves it at Q13 in *hi. */
/* @0x10025290 */
int32_t TV_STDCALL Synth_MulShr12(int32_t a, int32_t b, int32_t *hi)
{
    int32_t v = b * a;

    *hi = v >> 13;
    return v >> 12;
}

/* @0x10004750 */
uint8_t TV_THISCALL Synth_Gate(Engine *self, int32_t op)
{
    if (op == 3) {
        if (self->synth_19ad != 0)
            return 0;
        if (self->synth_19ae != 0)
            return 0;
        self->synth_19ae = 1;
        return 1;
    }
    if (op == 4) {
        self->synth_19ad = 1;
        self->synth_19ae = 0;
        return 1;
    }
    if (op == 5)
        return self->synth_19ad;
    if (op == 6) {
        self->synth_19ad = 0;
        return 1;
    }
    return 0;
}

/* The pitch-jitter LFSR: one step, returning the low six bits. */
static int32_t jitter(Engine *self)
{
    int32_t v = self->e_206c;
    int32_t nv = ((((v * 2) ^ v) & 2) << 6) + (v >> 1);

    self->e_206c = nv;
    return nv & 0x3f;
}

int tv_ext_clarity = 0;

/* Widen a formant's bandwidth at high speech rates.
 *
 * The byte offset into tables 6 and 7 is the bandwidth in hertz -- they hold
 * exp(-4*pi*i/Fs) and its square for i = offset/4 -- so widening is a plain
 * scale of the offset.  A wider bandwidth is a shorter impulse response, so
 * the resonator settles inside the phoneme instead of ringing on into the
 * next one, which is what fast speech otherwise sounds like.
 *
 * From TGSpeechBox by Tamas Geczy (MIT), which does the same thing to its
 * cascade bandwidths above a speed threshold; see NOTICE.
 */
static int32_t bw_widen(const Engine *self, int32_t off)
{
    int32_t row = self->rate_index, ramp, scale;

    if (!tv_ext_clarity || row <= TV_BW_ROW_START)
        return off;
    ramp = (row - TV_BW_ROW_START) * 256 / (TV_BW_ROW_FULL - TV_BW_ROW_START);
    if (ramp > 256)
        ramp = 256;
    scale = 256 + ramp * (TV_BW_MAX_Q8 - 256) / 256;
    off = (off * scale) >> 8;
    /* Table 6 is 180 entries of four bytes; the last one is offset 716. */
    if (off > 716)
        off = 716;
    return off & ~3;
}

/* The coefficient tables are indexed by byte offset. */
#ifdef TV_DIAG
/* The widest byte offset each resonator table is read at, so a voice that
 * walks off the end of one can be caught saying so.  Tables 6 and 7 are 180
 * int32 (720 bytes) and table 8 is 700 (2800); see docs/VOICES.md. */
long tv_diag_syn[10];
static int32_t syn_at(const Engine *self, int i, int32_t off);
#define SYN(i, off) syn_at(self, (i), (int32_t)(off))
#else
#define SYN(i, off) (*(const int32_t *)((const uint8_t *)self->syn_tab[i] + (off)))
#endif

/* @0x10002a40 */
#ifdef TV_DIAG
/* The five Q13 pole coefficients scaled to Q15 by multiplying by four.  A
 * radius near one puts the product at 32768, which does not fit, and a wrapped
 * coefficient is a filter that no longer decays.  Slot order follows
 * filt_coef: 5, 7, 9, 11, 15. */
long tv_diag_q15[5];
long tv_diag_q15_over[5];

static int32_t q15(int slot, int32_t v)
{
    long a = v < 0 ? -(long)v : (long)v;

    if (a > tv_diag_q15[slot])
        tv_diag_q15[slot] = a;
    if (v > 32767 || v < -32768)
        tv_diag_q15_over[slot]++;
    return v;
}
#define Q15(slot, v) q15((slot), (int32_t)(v))
#else
#define Q15(slot, v) (v)
#endif

#ifdef TV_DIAG
static int32_t syn_at(const Engine *self, int i, int32_t off)
{
    if (off > tv_diag_syn[i])
        tv_diag_syn[i] = off;
    return *(const int32_t *)((const uint8_t *)self->syn_tab[i] + off);
}
#endif

/*
 * OpenTV: a period a caller gave a frame (tv_tap_period), with the voice's
 * jitter on it.  The engine jitters a frame's pitch, `pitch`, into `jittered`
 * and makes a period of that; here the period given, `q`, is moved by the same
 * proportion instead -- q times pitch over jittered, rounded, in whatever units
 * q is in -- so a draw of 0, or a voice without jitter, leaves it exactly q.
 */
static int32_t with_jitter(int32_t q, int32_t pitch, int32_t jittered)
{
    if (jittered <= 0 || pitch <= 0)
        return q;
    return (int32_t)(((int64_t)q * pitch + jittered / 2) / jittered);
}

/* A voice's percentages on the four formants and their bandwidths; and where the fifth
 * then is. */
static int32_t voice_formants(int32_t *p, const int32_t *adj)
{
    int32_t v, t24;

    p[9] += (adj[0] * p[9]) / 100;
    p[13] += (adj[1] * p[13]) / 100;
    p[10] += (adj[2] * p[10]) / 100;
    if (p[10] > 0xff)
        p[10] = 0xff;
    p[14] += (adj[3] * p[14]) / 100;
    p[11] += (adj[4] * p[11]) / 100;
    p[15] += (adj[5] * p[15]) / 100;
    p[12] += (adj[6] * p[12]) / 100;
    v = p[11] + 0x14;
    if (v > p[12])
        p[12] = v;
    t24 = adj[8];
    v = (p[12] + 0x19) << 4;
    if (v > t24)
        t24 = v;
    return t24;
}

/*
 * The filters of the fifth formant to the second, and in `dc` what each of the last
 * three passes at nothing a second, which the friction is measured by.  The fourth is
 * moved, in p[12], if it is past the top of the band.
 */
static void formant_filters(const Engine *self, int32_t *p, const int32_t *adj, int32_t t24,
                            int32_t flag, int shorter, int32_t *dc, int16_t *coef)
{
    int32_t v, lo, t14 = 0;
    int no4;

    v = (int32_t)(int16_t)((int32_t)self->sample_rate / 2);
    if (v < t24) {
        coef[21] = 0x2000;
        coef[4] = 0;
        coef[5] = 0;
    } else {
        int32_t o9 = bw_widen(self, adj[9] & ~3);

        v = SYN(7, o9);
        lo = Synth_MulShr12(SYN(6, o9), SYN(8, ((t24 & ~6) >> 1)), &t14);
        coef[4] = (int16_t)lo;
        coef[5] = (int16_t)Q15(0, v * 4);
        coef[21] = (int16_t)((int16_t)((int16_t)v - (int16_t)t14) + 0x2000);
    }

    v = (int32_t)(int16_t)((int32_t)self->sample_rate / 2);
    no4 = shorter && (p[12] << 4) >= v - v / (self->sample_rate == 0x1f40 ? 8 : 16);
    if ((p[12] << 4) >= v)
        p[12] = (v - 0xa) >> 4;


    /* ---- F1: from adj[7] and p[12] ---------------------------------- */
    {
        int32_t o7 = bw_widen(self, adj[7] & ~3);

        dc[0] = SYN(7, o7);
        lo = Synth_MulShr12(SYN(6, o7), SYN(8, p[12] * 8), &t14);
        coef[6] = (int16_t)lo;
        coef[7] = (int16_t)Q15(1, dc[0] * 4);
        dc[0] = dc[0] - t14 + 0x2000;
        /* OpenTV: the engine leaves out a fifth formant that the band does not reach, but
         * a fourth it puts at the very top of it, which no stock voice minds and a voice
         * with a much shorter tract whistles with.  So one of ours that has such a tract
         * has it left out too, from a little under the top, where it is no better. */
        if (no4) {
            coef[6] = 0;
            coef[7] = 0;
            dc[0] = 0x2000;
        }
        coef[23] = (int16_t)dc[0];
    }

    /* ---- F2: from p[15] and p[11] ----------------------------------- */
    {
        int32_t off = bw_widen(self, (p[15] & ~1) * 2);
        int32_t bwoff = flag ? (((p[11] * 10) & ~6) >> 1) : (p[11] * 8);

        dc[1] = SYN(7, off);
        lo = Synth_MulShr12(SYN(6, off), SYN(8, bwoff), &t14);
        coef[8] = (int16_t)lo;
        coef[9] = (int16_t)Q15(2, dc[1] * 4);
        dc[1] = dc[1] - t14 + 0x2000;
        coef[25] = (int16_t)dc[1];
    }

    /* ---- F3: from p[14] and p[10] ----------------------------------- */
    {
        int32_t off = bw_widen(self, (p[14] & ~1) * 2);
        int32_t bwoff = flag ? (((p[10] * 10) & ~6) >> 1) : (p[10] * 4 + 0xfc);

        dc[2] = SYN(7, off);
        lo = Synth_MulShr12(SYN(6, off), SYN(8, bwoff), &t14);
        coef[10] = (int16_t)lo;
        coef[11] = (int16_t)Q15(3, dc[2] * 4);
        dc[2] = dc[2] - t14 + 0x2000;
        coef[27] = (int16_t)dc[2];
    }
}

/* How loud the friction through each of those is. */
static void friction_levels(const Engine *self, const int32_t *p, int32_t flag,
                            const int32_t *dc, int16_t *coef)
{
    int32_t v, k, d1, d2, d3, e1, e2, e3, t10, t18, t20, lo, hi;

    if (p[1] <= 0) {
        coef[20] = 0;
        coef[22] = 0;
        coef[24] = 0;
        coef[26] = 0;
        v = 0;
    } else {
        d1 = flag ? ((p[9] * 10) >> 5) : (p[9] >> 3);
        d2 = flag ? ((p[10] * 10) >> 5) : ((p[10] >> 2) + 0x10);
        e1 = g_tab_123b70[d1] * 2;
        t10 = e1 - g_tab_123b70[d2] - 0x2c;
        t18 = e1 + g_tab_123b70[d2] * 2 - 0xeb;
        d3 = flag ? ((p[11] * 10) >> 5) : (p[11] >> 1);
        e3 = (p[12] >> 1) - d3;
        e2 = d3 - d2;
        e1 = d2 - d1;
        if (e1 <= 2)
            e1 = 0;
        e2 -= 2;
        if (e2 <= 2)
            e2 = 0;
        e3 -= 5;
        if (e3 <= 2)
            e3 = 0;
#if !defined(TV_HOOK_BUILD)
        /* OpenTV: the table of these ends at 119.  Speech does not come near it, and
         * frames of a caller's own can. */
        if (self->fric_on) {
            e1 = e1 > 119 ? 119 : e1;
            e2 = e2 > 119 ? 119 : e2;
            e3 = e3 > 119 ? 119 : e3;
        }
#endif
        lo = g_tab_123d58[e2];
        hi = g_tab_123d58[e3];
        t20 = g_tab_123d58[e1];

        v = t10 + t20 * 2 + 0x1e + lo + p[1] + p[3];
        if (v < 0)
            v = 0;
        k = g_tab_123818[v];
        if (k > 0xa0)
            k = 0xa0;
        coef[26] = (int16_t)Synth_MulShr11(k, dc[2]);

        v = t18 + lo * 2 + 0x16 + hi + p[1] + p[4];
        if (v < 0)
            v = 0;
        if (v > 0xa0)
            v = 0xa0;
        coef[24] = (int16_t)(-(int16_t)Synth_MulShr11(g_tab_123818[v], dc[1]));

        v = t18 + hi * 2 + p[5] + p[1] + 0x11;
        if (v < 0)
            v = 0;
        if (v > 0xa0)
            v = 0xa0;
        coef[22] = (int16_t)Synth_MulShr11(g_tab_123818[v], dc[0]);
        if (self->sample_rate == 0x1f40)
            coef[22] = (int16_t)(coef[22] >> 1);

        v = t18 + p[1] + p[6] + 0x10;
        if (v < 0)
            v = 0;
        if (v > 0x9a)
            v = 0x9a;
        coef[20] =
            (int16_t)(-(int16_t)Synth_MulShr11(g_tab_123818[v],
                                               (int32_t)coef[21]));

        v = (int16_t)((int16_t)g_tab_1238ac[p[8] + p[1]] << 2);
    }
    coef[28] = (int16_t)v;
}

/*
 * OpenTV: the friction of a voice that asks for it in the filters of the voice it is
 * based on (TvVoiceDef), out of `own`, the tracks as they were before this voice's
 * percentages.  Synth_Generate has them from self->fric.  Returns 0 for a voice that
 * leaves it to the engine.
 */
static int own_friction(Engine *self, int32_t voice, int32_t *own, int32_t flag)
{
#if !defined(TV_HOOK_BUILD)
    int32_t level = tv_v_fric(voice), dc[3];
    const int32_t *adj;
    int16_t coef[40];
    int i;

    self->fric_on = level != TV_V_INHERIT;
    if (!self->fric_on)
        return 0;
    adj = tv_v_hiss(voice);
    formant_filters(self, own, adj, voice_formants(own, adj), flag, 0, dc, coef);
    friction_levels(self, own, flag, dc, coef);
    for (i = 0; i < 8; i++)
        self->fric[i] = coef[4 + i];
    /* to the nearest: a faint one is only ten or so to begin with */
    for (i = 20; i <= 28; i += 2)
        self->filt_coef[i] = tv_v_held((coef[i] * level + (coef[i] < 0 ? -50 : 50)) / 100);
    return 1;
#else
    (void)self;
    (void)voice;
    (void)own;
    (void)flag;
    return 0;
#endif
}

void TV_THISCALL Synth_Frame(Engine *self)
{
    int32_t p[22];
    int32_t own[22];                    /* OpenTV: before the voice's percentages */
    const int32_t *adj;
    int32_t pos, i, k, v, sr2, jit, t10, t14 = 0, t1c, t24;
    int32_t dc[3], lo;
    int32_t flag;
    int32_t f30, f31;                   /* OpenTV: the two jittered pitches */
    int32_t given = 0;                  /* OpenTV: a period tv_tap_period gave */
    int32_t breath = 0;                 /* OpenTV: and the noise in a breathy voice */
    int32_t span;                       /* OpenTV: the speed split's step (rs_span) */
    int16_t w;

    if (self->s3_1fe0 + self->trk_04 >= self->trk_0c)
        return;
    if (!Synth_Gate(self, 3))
        return;

    /* The three amplitude tracks must not dip below the floor. */
    for (i = 0; i < 3; i++) {
        uint8_t *q = self->trk_buf[13 + i] + (self->trk_04 & 0xff);

        if ((int32_t)*q * 2 < 0x2d)
            *q = 0x16;
    }

    pos = self->trk_04 & 0xff;
    k = pos >> 3;
    v = pos & 7;
    if ((uint32_t)self->trk_14[k] & g_s0_flag_lo[v]) {
        self->trk_34++;
        self->trk_14[k] = (uint8_t)(self->trk_14[k] & (uint8_t)~(uint8_t)g_s0_flag_lo[v]);
    }
    flag = self->s3_1fbd[k] & (uint8_t)g_s0_flag_lo[v];
    self->s3_1fbd[k] = (uint8_t)(self->s3_1fbd[k] & (uint8_t)~(uint8_t)g_s0_flag_lo[v]);

    for (i = 0; i < 22; i++)
        p[i] = self->trk_buf[i][pos];

    /* OpenTV: the speed split (above) */
    span = rs_span(self);
    if (span != TV_RATE_ONE) {
        if (self->rs_pos == self->trk_04 + 1)
            flag = self->rs_flag;           /* the same frame again: its bit was taken already */
        self->rs_pos = self->trk_04 + 1;
        self->rs_flag = flag;
        rs_resample(self, p, span);
        self->rs_left = self->rs_frac;      /* for the last frame (generate.c) */
        self->rs_step = span;
    } else {
        self->rs_frac = 0;
        self->rs_pos = 0;
        self->rs_step = 0;
    }

    /* OpenTV: the frame as it was read, for tvtts_phonemes_to_frames. */
    if (tv_tap_frame != NULL)
        tv_tap_frame(self);

    /* ---- per-voice adjustments -------------------------------------- */
    t1c = TV_V_OF(p[21]);
    /* OpenTV: where a voice of our own puts its pitch */
    p[17] = tv_v_pitched(t1c, self->stage_ctx[4].pitch, p[17]);
    memcpy(own, p, sizeof own);
    adj = tv_v_adjust(t1c);
    t24 = voice_formants(p, adj);
    if (tv_v_moved(t1c))
        tv_v_within(p, (int32_t)self->sample_rate / 2, tv_v_changed(t1c));
    p[18] = adj[13];
    p[19] = adj[14];
    p[2] += adj[12];
    if (p[2] > 0x6b)
        p[2] = 0x6b;

    /*
     * OpenTV: breathiness, as a floor rather than an offset.  Only while the
     * voice is actually sounding -- p[0] is the voicing amplitude -- so the
     * silence test below still sees a silent frame, and so an /h/ that already
     * asks for more than this keeps its own level.  A stock voice asks for 0
     * and nothing here runs.
     */
    {
        int32_t asp = tv_v_aspir(self->cur_voice);

        if (asp != 0 && p[0] != 0 && p[2] < asp)
            p[2] = asp;
    }

    /* ---- silence detection ------------------------------------------ */
    if (p[0] == 0 && p[1] == 0 && p[2] == 0) {
        if (self->e_2074 == 0)
            self->e_2074 = 1;
        self->e_2070++;
    } else {
        if (self->e_2074 == 1)
            self->e_2074 = 0;
        self->e_2070 = 0;
    }

    /* ---- the two half periods --------------------------------------- */
    if (p[0] == 0)
        p[17] = 0;
    p[17] <<= 1;
    if (p[17] == 0) {
        self->filt_coef[0] = 0;
        self->filt_coef[30] = 0;
        self->filt_coef[31] = 0;
        self->filt_coef[34] = 0;
        self->filt_coef[35] = 0;
    } else {
        if (p[17] == 0x45 || p[17] == 0x4a || p[17] == 0x4f ||
            p[17] == 0x54 || p[17] == 0x5a)
            p[17]++;

        jit = jitter(self);
        t10 = Synth_MulQ15(p[17], g_tab_5648[adj[10]]);
        v = Synth_MulQ15(t10, g_tab_56c8[jit]);
        self->filt_coef[30] = (int16_t)((int16_t)p[17] + v * 8);

        jit = jitter(self);
        v = Synth_MulQ15(t10, g_tab_56c8[jit]);
        self->filt_coef[31] = (int16_t)((int16_t)p[17] + v * 8);
        f30 = self->filt_coef[30];
        f31 = self->filt_coef[31];

        sr2 = (int32_t)self->sample_rate * 2;
        self->filt_coef[30] = (int16_t)((sr2 / (int32_t)self->filt_coef[30]) / 2);
        w = self->filt_coef[30];
        self->filt_coef[31] = (int16_t)((sr2 / (int32_t)self->filt_coef[31]) / 2);

        /*
         * OpenTV: a period the caller of tvtts_speak_frames_periods gave this
         * frame, in 256ths of a sample, in place of the two its pitch makes --
         * each with the voice's jitter on it, as the engine has just drawn it
         * for this frame's own pitch (with_jitter), so a creaky voice keeps its
         * creak.  The whole samples go in the slots, each a period less one as
         * Synth_Generate counts it, and what is left over goes to the port,
         * which adds a sample at the start of a period (tv_tap_latch) whenever
         * the leftovers make one.  w, which the open phase is worked out from
         * below, follows the slots.  The draws are the ones speech makes, so
         * the shimmer drawn after them is too.
         */
        if (tv_tap_period != NULL) {
            int32_t q = tv_tap_period(self);

            if (q >= 2 * 256) {
                int32_t q30 = with_jitter(q, p[17], f30);
                int32_t q31 = with_jitter(q, p[17], f31);

                q30 = q30 < 2 * 256 ? 2 * 256 : q30 > 0x7fff * 256 ? 0x7fff * 256 : q30;
                q31 = q31 < 2 * 256 ? 2 * 256 : q31 > 0x7fff * 256 ? 0x7fff * 256 : q31;
                self->filt_coef[30] = (int16_t)((q30 >> 8) - 1);
                self->filt_coef[31] = (int16_t)((q31 >> 8) - 1);
                w = self->filt_coef[30];
                given = 1;
                if (tv_tap_fraction != NULL)
                    tv_tap_fraction(self, q30 & 0xff, q31 & 0xff);
            }
        }

        self->filt_coef[0] = (int16_t)p[18];
        v = Synth_MulQ15((int32_t)w, p[19] << 11);
        v = Synth_MulQ15(v, g_tab_57c8[p[18]]);
        if (v > 0x8b)
            v = 0x8b;
        self->filt_coef[1] = (int16_t)g_tab_5848[v];
        /*
         * OpenTV: g_tab_5848 is 102940 over v, and v is how many samples each
         * half of the glottal pulse takes, a set share of the period.  Under 4
         * the table has nothing -- 102940 over 3 is past 16 bits -- and a 0
         * there is a pulse that never opens, so the voicing all but stops.
         * The engine's own pitches never get there, at 22 samples to the
         * period or more; a period given shorter does, and so does a voice that
         * a caller makes with a very short pulse, and they get the fastest
         * pulse there is, halves of 3.1 samples.  A frame with no pulse at
         * all, track 19 at 0, keeps none.
         */
        if ((given || tv_v_changed(t1c)) && v < 4 && p[19] > 0)
            self->filt_coef[1] = 0x7fff;

        self->filt_coef[34] = (int16_t)g_tab_123a48[p[0]];
        v = Synth_MulQ15((int32_t)self->filt_coef[34], g_tab_5a78[p[18]]);
        self->filt_coef[34] = (int16_t)v;
        v = Synth_MulQ15((int32_t)self->filt_coef[34], g_tab_5af8[p[19]]);
        v >>= 3;
        /* OpenTV: a voice of our own can ask for a quieter source, which is
         * what keeps its filter states inside 16 bits.  See TvVoiceDef. */
        v = tv_v_gain(self->cur_voice, v);
        /* OpenTV: and can hand a part of it to the noise.  Five of the noise's units are
         * one of the voice's, going by how TextAssist takes the two; and the voice's go by
         * how long the period is, in samples, so this is for one of the hundred hertz or so
         * that a level is meant for, whatever the pitch. */
        k = tv_v_noise(self->cur_voice);
        if (k != 0) {
            breath = v * ((int32_t)self->sample_rate / 344) * tv_v_noisy(k) / 250;
            v = v * (100 - k) / 100;
        }
        self->filt_coef[34] = (int16_t)v;
        w = tv_v_kept(tv_v_changed(t1c), (int16_t)(self->filt_coef[30] >> 2) * (int16_t)v);
        self->filt_coef[34] = w;
        self->filt_coef[35] = w;

        v = Synth_MulQ15((int32_t)w, g_tab_5688[adj[11]]);
        v = Synth_MulQ15(v, g_tab_56c8[jit]);
        self->filt_coef[34] = tv_v_kept(tv_v_changed(t1c), self->filt_coef[34] + (int16_t)(v << 3));

        jit = jitter(self);
        v = Synth_MulQ15((int32_t)self->filt_coef[35], g_tab_5688[adj[11]]);
        v = Synth_MulQ15(v, g_tab_56c8[jit]);
        self->filt_coef[35] = tv_v_kept(tv_v_changed(t1c), self->filt_coef[35] + (int16_t)(v << 3));
    }

    if (self->mute == 1)
        self->filt_coef[0] = (int16_t)(self->filt_coef[0] | 0x80);
    if (self->e_2070 > 2) {
        self->filt_coef[0] = (int16_t)(self->filt_coef[0] | 0x80);
        self->e_2070 = 2;
    }

    /* ---- the nasal branch and the first formant ---------------------- */
    /* OpenTV: the aspiration source follows the voice's gain too, or a
     * quieter voice is only half quieter and the noise still drives the
     * resonators as hard as ever. */
    self->filt_coef[16] =
        (int16_t)tv_v_gain(self->cur_voice, g_tab_1239bc[p[2]]);
    if (breath != 0) {
        breath += self->filt_coef[16];
        self->filt_coef[16] = (int16_t)(breath > 0x7fff ? 0x7fff : breath);
    }
    self->filt_coef[38] = (int16_t)*(const int32_t *)self->syn_tab[0];
    self->filt_coef[39] = (int16_t)*(const int32_t *)self->syn_tab[1];
    self->filt_coef[37] = (int16_t)*(const int32_t *)self->syn_tab[2];

    formant_filters(self, p, adj, t24, flag, tv_v_raised(t1c), dc,
                    self->filt_coef);

    /* ---- F4: from p[13] and p[9] ------------------------------------ */
    {
        int32_t off = bw_widen(self, (p[13] & ~1) * 2);
        int32_t bwoff = flag ? (((p[9] * 10) & ~6) >> 1) : ((p[9] & ~1) * 2);
        int32_t c36;

        c36 = SYN(7, off);
        lo = Synth_MulShr12(SYN(6, off), SYN(8, bwoff), &t14);
        self->filt_coef[14] = (int16_t)lo;
        self->filt_coef[15] = (int16_t)Q15(4, c36 * 4);
        c36 = c36 - t14 + 0x2000;
        if (c36 > 0x7ff)
            c36 = 0x7ff;
        self->filt_coef[36] = (int16_t)((int16_t)c36 << 4);
    }

    self->filt_coef[17] = (int16_t)tv_v_level(t1c);
    lo = Synth_MulShr12(self->syn_2038,
                        SYN(8, ((((p[16] & 0xfe) << 2) + 0xc0) & ~6) >> 1), &t14);
    self->filt_coef[32] = (int16_t)lo;
    self->filt_coef[29] =
        (int16_t)((int16_t)(*(const int32_t *)((const uint8_t *)self->syn_tab[9] +
                                               (p[16] & ~3))) * 2);

    /* ---- the amplitudes --------------------------------------------- */
    if (!own_friction(self, t1c, own, flag))
        friction_levels(self, p, flag, dc, self->filt_coef);

    if (span == TV_RATE_ONE)
        self->trk_04++;
    else
        rs_advance(self, span);
    self->synth_19ad = 1;
    self->synth_19ae = 0;
}
