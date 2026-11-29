/* The UI -> audio mailbox: semantics, then a two-thread stress test for torn reads. */
#include "test_common.h"
#include "paramq.h"
#include <SDL.h>

/* Every field of a published SynthParams derives from one integer. If the reader ever sees a
 * snapshot whose fields disagree, it was torn. */
static SynthParams make(unsigned v)
{
    SynthParams p;
    synth_params_default(&p);
    p.freq_hz = 100.0 + v;
    p.breath = (double)(v % 1000) / 1000.0;
    p.tone = v * 0.5;
    p.volume = v * 0.25;
    p.attack_ms = 1.0 + v;
    p.release_ms = 2.0 + v;
    p.gate = (int)(v & 1);
    p.vibrato = (int)(v & 3);
    p.tongued = (int)(v & 7);
    p.retrigger = v;
    return p;
}

static int consistent(const SynthParams *p, unsigned *v_out)
{
    unsigned v = p->retrigger;
    SynthParams e = make(v);
    *v_out = v;
    return p->freq_hz == e.freq_hz && p->breath == e.breath && p->tone == e.tone && p->volume == e.volume &&
           p->attack_ms == e.attack_ms && p->release_ms == e.release_ms && p->gate == e.gate &&
           p->vibrato == e.vibrato && p->tongued == e.tongued;
}

typedef struct { ParamQ *q; volatile int stop; unsigned published; } Writer;

static int writer_main(void *arg)
{
    Writer *w = (Writer *)arg;
    unsigned v = 1;
    while (!w->stop) {
        SynthParams p = make(v);
        paramq_publish(w->q, &p);
        w->published = v;
        v++;
    }
    return 0;
}

static void test_semantics(void)
{
    ParamQ q;
    SynthParams init = make(0), out, a = make(1), b = make(2);
    unsigned v;
    paramq_init(&q, &init);
    CHECK(paramq_fetch(&q, &out) == 0);          /* nothing new yet */
    CHECK(consistent(&out, &v) && v == 0);
    paramq_publish(&q, &a);
    CHECK(paramq_fetch(&q, &out) == 1);
    CHECK(consistent(&out, &v) && v == 1);
    CHECK(paramq_fetch(&q, &out) == 0);          /* already consumed */
    CHECK(consistent(&out, &v) && v == 1);       /* and the value persists */
    paramq_publish(&q, &a);
    paramq_publish(&q, &b);                      /* writer outruns reader: newest wins, never stale or blocked */
    CHECK(paramq_fetch(&q, &out) == 1);
    CHECK(consistent(&out, &v) && v == 2);
    CHECK(paramq_fetch(&q, &out) == 0);
}

static void test_stress(void)
{
    static ParamQ q;
    SynthParams init = make(0), out;
    Writer w;
    SDL_Thread *t;
    Uint32 end;
    unsigned last = 0, v, torn = 0, backwards = 0;
    unsigned long reads = 0, fresh = 0;

    paramq_init(&q, &init);
    w.q = &q; w.stop = 0; w.published = 0;
    t = SDL_CreateThread(writer_main, "writer", &w);
    CHECK(t != NULL);
    if (!t) return;
    end = SDL_GetTicks() + 500;
    while (SDL_GetTicks() < end) {
        int i;
        for (i = 0; i < 1000; i++) {
            if (paramq_fetch(&q, &out)) fresh++;
            reads++;
            if (!consistent(&out, &v)) torn++;
            if (v < last) backwards++;           /* a reader must never go back in time */
            last = v;
        }
    }
    w.stop = 1;
    SDL_WaitThread(t, NULL);
    printf("stress: %lu reads, %lu fresh, %u published, torn=%u backwards=%u\n", reads, fresh, w.published, torn, backwards);
    CHECK(torn == 0);
    CHECK(backwards == 0);
    CHECK(fresh > 100);
    CHECK(w.published > 1000);
}

int main(void)
{
    test_semantics();
    test_stress();
    TEST_DONE();
}
