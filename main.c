#include <stdio.h>
#include <pthread.h>

#include "channels.h"
#include "thread.h"

/*
 * Software redundancy among three threads TA, TB, TC.
 *
 *   - Each thread periodically runs its active function (fa/fb/fc) and, if a
 *     peer fails, inherits the peer's function (Consideracoes 2 and 3).
 *   - Error detection is a reasonableness test on the value received per
 *     channel; a single token travels the ring clockwise TA-TB-TC-TA (Rule 5),
 *     started by TA (Rule 8).
 *   - On a failure the two survivors communicate both ways and the detector
 *     warns its successor once with the error code -5 (Rules 6 and 7).
 *
 * The six directional channels mirror the diagram:
 *     AB, BC, CA  -> clockwise ring
 *     BA, CB, AC  -> reverse links, used after a failure
 */

int main(void)
{
    /* Line-buffered stdout so every event prints live, in order, even when
     * the output is redirected to a file or a pipe. */
    setvbuf(stdout, NULL, _IOLBF, 0);

    /* One channel per arrow in the diagram. */
    Channel AB, BC, CA;   /* clockwise */
    Channel BA, CB, AC;   /* reverse   */

    channel_init(&AB);
    channel_init(&BC);
    channel_init(&CA);
    channel_init(&BA);
    channel_init(&CB);
    channel_init(&AC);

    /* Hand the channels to the runtime and mark every thread alive. */
    redundancy_init(&AB, &AC, &BA, &BC, &CA, &CB);

    /* Each thread only needs its identity; shared state lives in thread.c. */
    ThreadState TA = { 'A', 0 };
    ThreadState TB = { 'B', 1 };
    ThreadState TC = { 'C', 2 };

    pthread_t A, B, C;

    pthread_create(&A, NULL, worker, &TA);
    pthread_create(&B, NULL, worker, &TB);
    pthread_create(&C, NULL, worker, &TC);

    /* Wait for all three so the dead thread is reaped too. */
    pthread_join(A, NULL);
    pthread_join(B, NULL);
    pthread_join(C, NULL);

    printf("\nSystem stopped.\n");
    return 0;
}
