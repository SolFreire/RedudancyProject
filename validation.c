#include "validation.h"

int reasonable(char sender_id, int value)
{
    switch (sender_id)
    {
        /* fa() must return 5; reasonable window on receipt is [5, 10]. */
        case 'A':
            return (value >= 5 && value <= 10);

        /* fb() must return 50; reasonable window on receipt is [50, 100]. */
        case 'B':
            return (value >= 50 && value <= 100);

        /* fc() must return 100; reasonable window on receipt is [50, 100]. */
        case 'C':
            return (value >= 50 && value <= 100);

        default:
            return 0;
    }
}
