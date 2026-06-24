#ifndef THREAD_H
#define THREAD_H

#include "channels.h"

/*
 * Per-thread identity passed to worker(). Everything else (who is alive, which
 * channels exist) is shared global state configured once by redundancy_init(),
 * because a failure detected by one thread must be visible to the others.
 */
typedef struct
{
    char id;     /* 'A', 'B' or 'C'        */
    int  index;  /*  0  ,  1  or  2         */
} ThreadState;

/*
 * Register the six directional channels with the runtime and mark all three
 * threads as alive. Must be called by main() before the workers start.
 * Channel naming: <from><to>, e.g. AB carries messages from A to B.
 */
void redundancy_init(Channel *AB, Channel *AC,
                     Channel *BA, Channel *BC,
                     Channel *CA, Channel *CB);

/* Thread entry point. arg points to a ThreadState. */
void *worker(void *arg);

#endif
