#include "paramq.h"

#define DIRTY 4

void paramq_init(ParamQ *q, const SynthParams *initial)
{
    q->buf[0] = q->buf[1] = q->buf[2] = *initial;
    q->back = 0;
    q->front = 1;
    SDL_AtomicSet(&q->mid, 2);
}

void paramq_publish(ParamQ *q, const SynthParams *p)
{
    int old;
    q->buf[q->back] = *p;
    SDL_MemoryBarrierRelease();
    old = SDL_AtomicSet(&q->mid, q->back | DIRTY);   /* swap our finished buffer into the middle slot */
    q->back = old & 3;                                /* and take whatever was there as the new scratch buffer */
}

int paramq_fetch(ParamQ *q, SynthParams *out)
{
    int fresh = 0;
    if (SDL_AtomicGet(&q->mid) & DIRTY) {
        int old = SDL_AtomicSet(&q->mid, q->front);   /* hand back our old buffer, take the newest */
        q->front = old & 3;
        SDL_MemoryBarrierAcquire();
        fresh = 1;
    }
    *out = q->buf[q->front];
    return fresh;
}
