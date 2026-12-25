// N3096 6.3.2.3, 6.5.9, 6.5.16.1 and 7.21; N3220 6.3.2.3, 6.5.10, 6.5.17.2 and 7.21.
// PEER: observer.cpp
// EXIT: 0

#include "message.h"

int clear_message(MessageRef const message, int keep)
{
    if (message == 0)
        return 11;
    if (keep != 0)
        return 13;
    message->text = MESSAGE_NULL;
    message->workspace = (0x0UL);
    message->label = ((void *)(0U));
    message->description = (nullptr);
    return 17;
}

int missing_text(const char *text)
{
    return (0x0UL) == text;
}

int present_text(const char *text)
{
    return text != (nullptr);
}
