union Slot { unsigned char byte; int code; };
struct Frame { union Slot slot; int tail; };

int main(void)
{
    union Slot source = {.code = 1031};
    struct Frame frame = {source, 17};
    if (frame.slot.code != 1031) return 1;
    return frame.tail != 17;
}
