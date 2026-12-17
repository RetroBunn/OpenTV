/*
 * General British: a language row over the American engine.
 *
 * Every other language here owns a front end, decompiled from its own DLL.
 * This one owns none, and should not: GB and GA are the same language, and
 * the text analysis, the lexicon, the letter-to-sound rules, the stress rules
 * and the prosody are wanted exactly as they are.  What differs is the
 * vowels, and src/engine/gb.c moves those by re-aiming stage 3's formant
 * targets.
 *
 * So this file is thin on purpose.  An engine is made as the American one is and
 * told that it is British, which keeps the two rows independent though they share
 * the code, and the corpus untouched, because without that every accessor in gb.c
 * is the array subscript it replaced.  What is left to say is what the voices are
 * called.
 *
 * Why an accent is a language row and not a voice: a voice in this engine is
 * fifteen numbers that scale the formants uniformly (docs/VOICES.md), which
 * is vocal-tract length.  An accent moves vowels relative to each other --
 * GB's LOT is 122 Hz closer in F1 than GA's while its STRUT is 48 Hz opener
 * -- and no single scale factor does that.  The ten voices are ten tracts
 * and are accent-independent, which is why the same ten speak GB here.
 */
#include "tvtts.h"
#include "tvtts_port.h"

void *engb_create(uint32_t sample_rate)
{
    void *s = en_create(sample_rate);

    en_set_british(s, 1);
    return s;
}

/*
 * The speakers are the American ones -- a voice in this engine is a vocal
 * tract and a tract has no accent -- but they cannot keep their names.  The
 * API numbers voices in one run across every language and tests that the
 * names in that run are distinct, so a second Peter would collide with the
 * first and make "Peter" ambiguous to any caller that resolves by name.
 *
 * Approved, and one table to change.  Each sits in the same place as its
 * American counterpart -- the plain first voice, the eager one, the deep one,
 * the old one, the two women -- and is a name a British speaker would
 * actually be called.  "Gramps Amos" swaps the American "Grandpa" for the
 * British word and keeps Amos.
 */
static const char *const g_engb_names[] = {
    "Nigel",            /* 0, for Peter: the plain one the tables were written for */
    "Clive",            /* 1, for Sidney */
    "Eager Edwin",      /* 2, for Eager Eddie */
    "Deep Duncan",      /* 3, for Deep Douglas */
    "Rupert",           /* 4, for Biff */
    "Gramps Amos",      /* 5, for Grandpa Amos */
    "Malcolm",          /* 6, for Melvin */
    "Alistair",         /* 7, for Alex */
    "Fiona",            /* 8, for Wanda */
    "Imogen",           /* 9, for Julia */
    "Bernard",          /* 10, for Frank, the deep voice OpenTV added */
    "Robin",            /* 11, for Kit, a child, and the rest of TextAssist's */
    "Harold",           /* 12, for Harry */
    "Jack",             /* 13, for Johnny, a small child */
    "Moira",            /* 14, for Rita */
    "Toby",             /* 15, for Timmy, a child */
    "Gwen",             /* 16, for Wendy */
};

#define TV_ENGB_NAMES ((int)(sizeof g_engb_names / sizeof g_engb_names[0]))

/* As many as there are names for: a voice put on the American engine is not a British
 * one until it has a name here. */
int engb_voice_count(void)
{
    int n = en_voice_count();

    return n < TV_ENGB_NAMES ? n : TV_ENGB_NAMES;
}

const char *engb_voice_name(int voice)
{
    if (voice >= 0 && voice < TV_ENGB_NAMES)
        return g_engb_names[voice];
    /* A voice added to the English engine without a British name here still
     * has to answer with something unique, so fall back rather than return
     * NULL -- which the API treats as "no such voice". */
    return en_voice_name(voice);
}
