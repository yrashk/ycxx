// N3096 6.7.10 and 6.5.16.1. A different union with the same members cannot initialize the slot.
// FLAGS: -pedantic-errors
union Slot { unsigned char byte; int code; };
union Other { unsigned char byte; int code; };
struct Frame { union Slot slot; int tail; };

int bad(void)
{
    union Other source = {.code = 1031};
    struct Frame frame = {source, 17};
    return frame.tail;
}
//! error@10:27
