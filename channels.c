#include "channels.h"

void channel_init(Channel *c)
{
    c->value = 0;
    c->ready = 0;

    pthread_mutex_init(&c->mutex, NULL);
    pthread_cond_init(&c->condition, NULL);
}

void send_message(Channel *c, int value)
{
    pthread_mutex_lock(&c->mutex);

    /* Wait until the slot is free (previous message consumed). */
    while (c->ready)
    {
        pthread_cond_wait(&c->condition, &c->mutex);
    }

    c->value = value;
    c->ready = 1;

    pthread_cond_signal(&c->condition);
    pthread_mutex_unlock(&c->mutex);
}

int receive_message(Channel *c)
{
    pthread_mutex_lock(&c->mutex);

    /* Wait until a message is available. */
    while (!c->ready)
    {
        pthread_cond_wait(&c->condition, &c->mutex);
    }

    int value = c->value;
    c->ready  = 0;

    pthread_cond_signal(&c->condition);
    pthread_mutex_unlock(&c->mutex);

    return value;
}
