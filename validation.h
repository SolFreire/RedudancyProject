#ifndef VALIDATION_H
#define VALIDATION_H

/*
 * Reasonableness test ("teste de razoabilidade").
 *
 * A received value is judged by WHO produced it, because the expected range
 * depends on the sender's active function (assignment, Consideracao 1):
 *
 *     sender 'A'  -> value of fa(), accepted in  [5, 10]
 *     sender 'B'  -> value of fb(), accepted in  [50, 100]
 *     sender 'C'  -> value of fc(), accepted in  [50, 100]
 *
 * Keying the test by sender id (instead of by receiver) is what lets the
 * check stay correct after a failure, when the ring reconfigures and a thread
 * starts receiving from a different predecessor.
 *
 * Returns 1 if 'value' is reasonable for that sender, 0 otherwise.
 */
int reasonable(char sender_id, int value);

#endif
