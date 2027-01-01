// [dcl.init.aggr]. An unrelated union cannot initialize the slot.
union Slot { unsigned char byte; int code; };
union Other { unsigned char byte; int code; };
struct Frame { Slot slot; int tail; };

int bad()
{
    Other source;
    source.code = 1031;
    Frame frame = {source, 17}; //! error
    return frame.tail;
}
