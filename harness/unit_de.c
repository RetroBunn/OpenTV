/*
 * Unit comparisons between CGRM_DE.DLL functions and the decompiled
 * replacements in lang/deu/engine/.  Run with hooks disabled so the original
 * entry points are intact:
 *
 *     tvh_hook_de.exe -H none -U all TruVoice/CGRM_DE.DLL x x
 *
 * As for Italian, this is the synthesiser's suite, and tools/fuzz.py does for
 * the rest what a text can.
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "de_engine.h"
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
 * The suite Spanish runs, on German's Synth_Generate at 0x10009e30. */
#define UNIT_SYNTH_ORIG 0x10009e30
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
