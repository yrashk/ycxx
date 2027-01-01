struct Pair { int x; int y; };
union Slot { struct Pair pair; int code; };
struct Frame { int head; union Slot slot; int tail; };
static struct Frame frame = {11, 13, 17, 19};

int main(void)
{
    if (frame.head != 11) return 1;
    if (frame.slot.pair.x != 13) return 2;
    if (frame.slot.pair.y != 17) return 3;
    return frame.tail != 19;
}
