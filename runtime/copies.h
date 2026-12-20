/* Routines the program copies into memory and patches before it calls them. The copy is checked against the one that was lifted. */
#pragma once
#include <stdint.h>

typedef struct {
    uint32_t source, length;
    void (*lifted)(void);
    const uint32_t *patched; /* address, size pairs; ends with 0, 0 */
} copied_routine;

extern const copied_routine copied_routines[]; /* ends with length 0 */
