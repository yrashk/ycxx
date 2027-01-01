// [class.union] and [dcl.init.aggr]. Activate the second member before copying the union.
// EXIT: 0
union Slot { unsigned char byte; int code; };
struct Frame { union Slot slot; int tail; };

int main()
{
    Slot source;
    source.code = 1031;
    Frame frame = {source, 17};
    if (frame.slot.code != 1031) return 1;
    return frame.tail != 17;
}
