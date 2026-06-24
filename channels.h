#ifndef CHANNELS_H
#define CHANNELS_H

#include <pthread.h>

/*
 * Single directional communication channel (one-slot rendezvous).
 *
 *   ready == 0  -> empty   (no message waiting)
 *   ready == 1  -> full    (one message available)
 *
 * Each Channel models exactly ONE direction between two threads, matching the
 * "Canal XY" arrows of the assignment diagram (Canal AB, Canal BC, Canal CA
 * for the clockwise ring, plus the reverse Canal BA, Canal CB, Canal AC that
 * become active when a thread fails and the two survivors talk both ways).
 */
typedef struct
{
    int             value;      /* payload currently in the slot         */
    int             ready;      /* 0 = empty, 1 = a message is waiting    */
    pthread_mutex_t mutex;      /* protects value/ready                   */
    pthread_cond_t  condition;  /* signalled when the slot changes state  */
} Channel;

/* Initialise an empty channel. */
void channel_init(Channel *c);

/*
 * Blocking send. Waits until the previous message has been consumed, then
 * deposits 'value'.
 */
void send_message(Channel *c, int value);

/*
 * Blocking receive. Waits until a message is available and returns it.
 */
int receive_message(Channel *c);

#endif
