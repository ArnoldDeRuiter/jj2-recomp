/* Calls into routines the program copied to memory: check the copy, hand the patched values to the lifted routine, and call that. */
#include "machine.h"
#include "copies.h"
#include <string.h>

static int matches(const copied_routine *c, const uint8_t *copy)
{
    static uint8_t seen[0x10000];
    if (c->length > sizeof seen) hle_fatal("a copied routine of %u bytes", c->length);
    memcpy(seen, copy, c->length);
    for (const uint32_t *p = c->patched; *p; p += 2) memcpy(seen + (*p - c->source), hle_ptr(*p), p[1]);
    return !memcmp(seen, hle_ptr(c->source), c->length);
}

uint32_t g_join_entry;

/* A mixing stage with nothing to do is a single RET, which the program writes itself. */
static void empty(void) { g_esp += 4; }

/* win32hle asks for every address the program jumps to. One that is neither lifted nor copied stops the run. */
recomp_func_t recomp_lookup_manual(uint32_t va)
{
    const recomp_func_t lifted = recomp_lookup(va);
    if (lifted || va == RECOMP_RETADDR) return lifted;
    if (va >= 0x10000u) {
        const uint8_t *copy = hle_ptr(va);
        if (*copy == 0xC3) return empty;
        for (const copied_routine *c = copied_routines; c->length; c++) {
            if (!matches(c, copy)) continue;
            for (const uint32_t *p = c->patched; *p; p += 2) memcpy(hle_ptr(*p), copy + (*p - c->source), p[1]);
            return c->lifted;
        }
    }
    hle_fatal("the program went to %08X, which was not lifted, from %08X", va, g_cur_func);
    return 0;
}
