/*
 * The reset chain.
 *
 * Engine_Reset calls eleven of these in a fixed order and Engine_Init calls
 * the same set; between them they put every subsystem back to its starting
 * state.  They are almost all stores.
 *
 * What none of them puts back is four bytes and fields: s3_class, e_2074, the
 * first of them, and d2_ask, which says that the sentence is a question and is
 * read before the first sentence has been looked at.  The object was on the engine
 * thread's stack, and they were whatever was there: the recording of the original
 * can only be reproduced with d2_ask set (docs/FRENCH.md).  Here they are nought.
 */
#include "fr_engine.h"

/* @0x100077a0 */
void TV_THISCALL Preformat_Reset(Engine *self)
{
    self->esc_state = 1;
    self->pre_busy = 0;
}

/* @0x10019700 */
void TV_THISCALL Prosody_Reset(Engine *self)
{
    self->e_206c = 85;          /* the default pitch */
    self->e_2074 = 0;
    self->e_2070 = 0;
}

/*
 * The synthesis tables and resonator constants for the output sample rate.
 *
 * The original builds both coefficient sets on the stack as int32 immediates
 * and narrows the chosen one into filt_coef with "mov word ptr [ecx], si";
 * they are written out as int16 tables here, which is the same thing and
 * readable.  English does exactly the same, with the two arrays in the
 * opposite stack halves.
 *
 * All twenty tables the two engines select between are byte-identical, and
 * so are the six resonator constants.  The 11 kHz coefficients are English's
 * to the bit.  The 8 kHz ones are not: this engine has -23934 and 17481
 * where the 1997 English build has -24759 and 20770, which are its own
 * 11 kHz values in those two slots.  Two coefficients out of forty, in the
 * rate the phone-quality output uses -- a real difference between the
 * generations rather than a transcription slip, since English's own tables
 * were re-read out of CGRM_EN.DLL to check it.
 */
/* @0x10055fd0 */ extern const uint8_t g_syn8k_9[];
/* @0x100562e8 */ extern const uint8_t g_syn8k_6[];
/* @0x10056888 */ extern const uint8_t g_syn8k_7[];
/* @0x10057648 */ extern const uint8_t g_syn8k_8[];
/* @0x10058cc8 */ extern const uint8_t g_syn8k_0[];
/* @0x10058cf0 */ extern const uint8_t g_syn8k_1[];
/* @0x10058d18 */ extern const uint8_t g_syn8k_2[];
/* @0x10058db8 */ extern const uint8_t g_syn8k_3[];
/* @0x10058de0 */ extern const uint8_t g_syn8k_4[];
/* @0x10058e08 */ extern const uint8_t g_syn8k_5[];
/* @0x10055f88 */ extern const uint8_t g_syn11k_9[];
/* @0x10056018 */ extern const uint8_t g_syn11k_6[];
/* @0x100565b8 */ extern const uint8_t g_syn11k_7[];
/* @0x10056b58 */ extern const uint8_t g_syn11k_8[];
/* @0x10058c50 */ extern const uint8_t g_syn11k_0[];
/* @0x10058c78 */ extern const uint8_t g_syn11k_1[];
/* @0x10058ca0 */ extern const uint8_t g_syn11k_2[];
/* @0x10058d40 */ extern const uint8_t g_syn11k_3[];
/* @0x10058d68 */ extern const uint8_t g_syn11k_4[];
/* @0x10058d90 */ extern const uint8_t g_syn11k_5[];

static const int16_t filt_coef_8k[40] = {
    0, 0, -23934, 17481, 0, 0, 0, 25889, 0, 0,
    0, 0, 30914, 30245, 0, 0, 0, 0, 0, 8192,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 30245, 0, 0, 0, 11354, 0, 0,
};

static const int16_t filt_coef_11k[40] = {
    0, 0, -24759, 20770, -24550, 28898, -19553, 27618, 0, 0,
    0, 0, 31521, 30905, 0, 0, 0, 17368, 0, 8192,
    0, 27691, 0, 25148, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 30905, 0, 0, 0, 11354, 0, 0,
};

/* Initial raw value of each synthesis parameter track: the English engine's 22
 * values to the byte. */
/* @0x10055740 */
extern const uint8_t g_param_init[22];

/* @0x10018d60 */
void TV_THISCALL Synth_InitFilters(Engine *self)
{
    const int16_t *coef;
    int i;

    self->synth_19ad = 0;
    self->synth_19ae = 0;
    self->synth_hold = 0;
    if (self->sample_rate == 8000) {
        self->syn_tab[9] = g_syn8k_9;
        self->syn_tab[6] = g_syn8k_6;
        self->syn_tab[7] = g_syn8k_7;
        self->syn_tab[8] = g_syn8k_8;
        self->syn_tab[0] = g_syn8k_0;
        self->syn_tab[1] = g_syn8k_1;
        self->syn_tab[2] = g_syn8k_2;
        self->syn_tab[3] = g_syn8k_3;
        self->syn_tab[4] = g_syn8k_4;
        self->syn_tab[5] = g_syn8k_5;
        self->syn_2038 = -7870;
        self->syn_203c = 7281;
        self->syn_2040 = -6472;
        coef = filt_coef_8k;
    } else {
        self->syn_tab[9] = g_syn11k_9;
        self->syn_tab[6] = g_syn11k_6;
        self->syn_tab[7] = g_syn11k_7;
        self->syn_tab[8] = g_syn11k_8;
        self->syn_tab[0] = g_syn11k_0;
        self->syn_tab[1] = g_syn11k_1;
        self->syn_tab[2] = g_syn11k_2;
        self->syn_tab[3] = g_syn11k_3;
        self->syn_tab[4] = g_syn11k_4;
        self->syn_tab[5] = g_syn11k_5;
        self->syn_2038 = -7956;
        self->syn_203c = 7521;
        self->syn_2040 = -6905;
        coef = filt_coef_11k;
    }
    for (i = 0; i < 40; i++)
        self->filt_coef[i] = coef[i];
}

/* The sample rate arrives as the engine's own int16 field and is divided by
 * 100 in 16 bits, which is what o_rate_div100 holds for the rest of the run. */
/* @0x1000af10 */
void TV_THISCALL Output_Reset(Engine *self, int16_t sample_rate)
{
    int i;

    self->o_2080 = 0;
    self->o_207e = 0;
    self->o_207c = 0;
    self->o_207a = 0;
    self->o_20dc = 0;
    self->o_2076 = 0;
    self->o_20e4 = 0;
    self->o_208a = 0;
    self->o_20e0 = 0;
    self->o_2086 = 0;
    self->o_2082 = 0;
    self->o_20ac = 0;
    self->o_20aa = 0;
    self->o_208e = 0;
    self->o_208c = 0;
    for (i = 0; i < 22; i++)
        self->o_20ae[i] = 0;
    for (i = 0; i < 11; i++)
        self->o_2092[i] = 0;
    self->o_20a8 = 0;
    self->o_2088 = 0xaaaa;
    self->o_rate_div100 = (int16_t)(sample_rate / 100);
}

