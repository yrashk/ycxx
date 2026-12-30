#include "records.h"

int stream_reset(const struct StreamState *stream)
{
    if (stream == 0 || !stream->state || !stream->zalloc)
        return -17;
    return 29;
}

int pending_state(const struct StreamState *const stream)
{
    if (!(stream->pending))
        return 43;
    return -5;
}
