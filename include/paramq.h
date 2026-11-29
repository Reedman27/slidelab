#ifndef SLIDELAB_PARAMQ_H
#define SLIDELAB_PARAMQ_H
#include <SDL_atomic.h>
#include "synth.h"

/* Wait-free single-producer / single-consumer "latest value" mailbox (a triple buffer).
 *
 *   UI thread:    paramq_publish()   - never blocks, never allocates
 *   audio thread: paramq_fetch()     - never blocks, never allocates, always returns a whole,
 *                                      consistent SynthParams (never a half-written one)
 *
 * Old values are simply overwritten: the audio thread only ever cares about the newest state. */
typedef struct ParamQ {
    SynthParams buf[3];
    SDL_atomic_t mid;     /* index of the middle buffer, bit 2 set = holds unread data */
    int back;             /* writer-owned buffer index */
    int front;            /* reader-owned buffer index */
} ParamQ;

void paramq_init(ParamQ *q, const SynthParams *initial);
void paramq_publish(ParamQ *q, const SynthParams *p);                 /* producer only */
int  paramq_fetch(ParamQ *q, SynthParams *out);                       /* consumer only; 1 if newer than last fetch */
#endif
