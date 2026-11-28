/*
 * Unit comparisons between CGRM_IT.DLL functions and the decompiled
 * replacements in lang/ita/engine/.  Run with hooks disabled so the original
 * entry points are intact:
 *
 *     tvh_hook_it.exe -H none -U all TruVoice/CGRM_IT.DLL
 *
 * The corpus says whether the engine still sounds the same.  It cannot say
 * anything about a block it never runs, and with the corpus as it stands a
 * third of the blocks in the functions written so far are never run.  A unit
 * case calls the original and the C on the same state and compares everything
 * afterwards, so it reaches what no text can.
 *
 * This is the beginning of Italian's suite, not the whole of it: Spanish's
 * harness/unit_es.c is nine thousand lines, and what it covers that Italian
 * shares has still to be brought across.  What is here is the one suite that
 * could not wait -- the synthesiser, which the two compilers scheduled so
 * differently that tools/xsame.py cannot follow one through the other.
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "it_engine.h"
#include "unit.h"

static Engine *g_a, *g_b;

static int alloc_engines(void)
{
    if (g_a && g_b)
        return 0;
    g_a = (Engine *)VirtualAlloc(NULL, sizeof(Engine), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    g_b = (Engine *)VirtualAlloc(NULL, sizeof(Engine), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!g_a || !g_b) {
        fprintf(stderr, "out of memory\n");
        return 2;
    }
    return 0;
}

/* ---- the frame generator ---------------------------------------------------
 * The suite Spanish runs, on Italian's Synth_Generate at 0x10009c00. */
#define UNIT_SYNTH_ORIG 0x10009c00
#include "unit_synth.h"

int unit_run(const char *name)
{
    if (alloc_engines())
        return 2;
    if (!strcmp(name, "synth")) return unit_synth();
    if (!strcmp(name, "all"))
        return unit_synth();
    fprintf(stderr, "unknown unit test %s\n", name);
    return 2;
}
