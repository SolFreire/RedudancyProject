#include <stdio.h>
#include <unistd.h>
#include <pthread.h>

#include "thread.h"
#include "functions.h"
#include "channels.h"
#include "validation.h"

/* ------------------------------------------------------------------ */
/*  Tunable parameters                                                 */
/* ------------------------------------------------------------------ */

#define PERIOD_US     250000   /* pause between periodic executions (us) */

/*
 * There is NO simulated/injected failure. A thread is considered failed only
 * when the value it actually transmits is judged unreasonable by its receiver.
 * To test robustness, edit functions.c so that fa(), fb() or fc() returns a
 * value outside its window (see validation.c) — the system will detect it and
 * reconfigure on its own.
 */

/* ------------------------------------------------------------------ */
/*  Shared infrastructure (configured once by redundancy_init)         */
/* ------------------------------------------------------------------ */

/*
 * CH[from][to] is the directional channel from thread 'from' to thread 'to'.
 * Index convention: A = 0, B = 1, C = 2. The diagonal is unused (NULL).
 *
 * NOTE: the channels are the ONLY shared state. There is deliberately no shared
 * "who is alive" array: a thread learns about a failure exclusively through the
 * messages it receives (a direct unreasonable value, or a -5 notice). Each
 * thread keeps its OWN private liveness view (see worker()), so e.g. TA can
 * only know that TB failed because TC told it so over Canal CA.
 */
static Channel *CH[3][3];

void redundancy_init(Channel *AB, Channel *AC,
                     Channel *BA, Channel *BC,
                     Channel *CA, Channel *CB)
{
    CH[0][1] = AB;  CH[0][2] = AC;
    CH[1][0] = BA;  CH[1][2] = BC;
    CH[2][0] = CA;  CH[2][1] = CB;
}

/* ------------------------------------------------------------------ */
/*  Helpers over a thread's PRIVATE 'alive' view (no locks needed)     */
/* ------------------------------------------------------------------ */

static int num_alive(const int *alive)
{
    return alive[0] + alive[1] + alive[2];
}

/* First operational thread (in this view) scanning clockwise from 'home'
 * (inclusive). This is the thread that "owns" — and runs — home's function. */
static int owner_of(const int *alive, int home)
{
    for (int k = 0; k < 3; k++)
    {
        int cand = (home + k) % 3;
        if (alive[cand]) return cand;
    }
    return home;
}

/* Next operational thread clockwise after 'me' (the message successor). */
static int next_alive(const int *alive, int me)
{
    for (int k = 1; k <= 3; k++)
    {
        int cand = (me + k) % 3;
        if (alive[cand]) return cand;
    }
    return me;
}

/* Previous operational thread clockwise before 'me' (the message predecessor). */
static int prev_alive(const int *alive, int me)
{
    for (int k = 1; k <= 3; k++)
    {
        int cand = (me - k + 3) % 3;
        if (alive[cand]) return cand;
    }
    return me;
}

/* ------------------------------------------------------------------ */
/*  Periodic execution of the active functions (redundancy)            */
/* ------------------------------------------------------------------ */

/*
 * A thread runs every function it currently "owns" (in its own view). Normally
 * each thread owns only its own function; once it learns a peer failed, the
 * survivor inherits the dead thread's function (owner_of scans clockwise), so
 * fa/fb/fc keep running. If only one thread remains it owns all three
 * (Consideracao 3).
 */
static void execute_active_functions(const int *alive, int me, char id)
{
    if (owner_of(alive, 0) == me) { printf("   [exec] T%c runs fa() -> %d\n", id, fa()); }
    if (owner_of(alive, 1) == me) { printf("   [exec] T%c runs fb() -> %d\n", id, fb()); }
    if (owner_of(alive, 2) == me) { printf("   [exec] T%c runs fc() -> %d\n", id, fc()); }

    usleep(PERIOD_US);
}

/* Value a thread forwards to its successor: the result of its OWN active
 * function. The receiver validates it through reasonable(sender_id, value),
 * so the sender always transmits its identity function's value. */
static int identity_value(char id)
{
    switch (id)
    {
        case 'A': return fa();
        case 'B': return fb();
        case 'C': return fc();
        default:  return 0;
    }
}

/* ------------------------------------------------------------------ */
/*  Worker                                                             */
/* ------------------------------------------------------------------ */

void *worker(void *arg)
{
    ThreadState *self = arg;
    char id = self->id;
    int  me = self->index;

    /*
     * PRIVATE liveness view: this thread's own belief about who is operational.
     * It starts "everyone alive" and is updated ONLY by messages this thread
     * receives. There is no shared array, so a failure becomes known here only
     * through the channels — never by peeking at another thread's memory.
     */
    int alive[3] = { 1, 1, 1 };

    int notified = 0;  /* have we already emitted the single -5 notice? */
    int lone_msg = 0;  /* printed the "sole survivor" banner already?   */

    /*
     * Rule 8 + diagram step 1 for TA: "Inicia comunicacao enviando 5 para TB."
     * Exactly one token is injected into the ring, by TA, before the loop.
     * From then on every thread does receive -> test -> forward, so a single
     * token circulates clockwise (Rule 5: TA-TB-TC-TA...) with no deadlock.
     */
    if (id == 'A')
    {
        int succ = next_alive(alive, me);
        int v    = identity_value(id);
        printf("[INIT]  T%c sends %d to T%c via Canal %c%c   (initiates the ring, Rule 8)\n",
               id, v, 'A' + succ, id, 'A' + succ);
        send_message(CH[me][succ], v);
    }

    /* The functions run periodically forever (the program is a real-time
     * service). Stop it with Ctrl+C. */
    while (1)
    {
        /* 1. Periodic execution of the active/inherited functions. */
        execute_active_functions(alive, me, id);

        /* 2. Sole survivor (in MY view): runs every function, no communication
         *    (Rules 3 and 6 — a lone thread neither sends nor receives). */
        if (num_alive(alive) == 1)
        {
            if (!lone_msg)
            {
                printf("[SOLE SURVIVOR] T%c is the only thread left -> "
                       "runs fa(), fb() and fc(); no communication (Rules 3 & 6)\n", id);
                lone_msg = 1;
            }
            continue;
        }

        /* 3. Receive the token from the current predecessor. */
        int pred = prev_alive(alive, me);
        int val  = receive_message(CH[pred][me]);

        /* Log every reception: value, sender and the channel it came through. */
        printf("T%c receives %d from T%c via Canal %c%c\n",
               id, val, 'A' + pred, 'A' + pred, id);

        /* 4a. The predecessor forwarded a failure notice (-5). The thread that
         *     actually failed is the remaining one (neither us nor pred). This
         *     is the ONLY way we learn about a failure two hops back — e.g. TA
         *     learns TB failed solely because TC sent -5 over Canal CA. */
        if (val == -5)
        {
            int failed = 3 - me - pred;
            alive[failed] = 0;   /* update OUR private view */
            printf("[RECONFIGURE] T%c got -5 -> learns T%c failed; "
                   "now communicates both ways with T%c\n",
                   id, 'A' + failed, 'A' + prev_alive(alive, me));

            /* Keep the single token alive: forward our value to the new
             * successor so the two survivors settle into bidirectional ping-pong. */
            if (num_alive(alive) >= 2)
            {
                int succ = next_alive(alive, me);
                int v    = identity_value(id);
                printf("T%c sends %d to T%c via Canal %c%c\n",
                       id, v, 'A' + succ, id, 'A' + succ);
                send_message(CH[me][succ], v);
            }
            continue;
        }

        /* 4b. Reasonableness test on the received value, keyed by the sender. */
        if (!reasonable('A' + pred, val))
        {
            printf("[FAILURE DETECTED] T%c finds value %d from T%c unreasonable "
                   "-> T%c failed\n", id, val, 'A' + pred, 'A' + pred);

            alive[pred] = 0;     /* OUR view: predecessor is gone (Rule 6) */
            printf("   T%c inherits T%c's function (will run it from now on)\n",
                   id, 'A' + pred);

            /* Rule 7: inform the successor of the failure exactly once, with -5,
             * but only while a ring of two still exists. The dead predecessor's
             * function is inherited automatically (owner_of) next iteration. */
            if (!notified && num_alive(alive) >= 2)
            {
                int succ = next_alive(alive, me);
                printf("   T%c notifies T%c with -5 via Canal %c%c "
                       "(single failure notice, Rule 7)\n",
                       id, 'A' + succ, id, 'A' + succ);
                send_message(CH[me][succ], -5);
                notified = 1;
            }
            continue;
        }

        /* 4c. Value is reasonable -> forward our own function's value clockwise.
         *     If our own function has been tampered with (functions.c), this is
         *     where the wrong value goes out and our successor will catch it. */
        int succ = next_alive(alive, me);
        int out  = identity_value(id);

        printf("T%c sends %d to T%c via Canal %c%c\n",
               id, out, 'A' + succ, id, 'A' + succ);
        send_message(CH[me][succ], out);
    }

    return NULL;
}
