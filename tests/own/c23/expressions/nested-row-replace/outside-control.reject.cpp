// [dcl.init.aggr]. Use a third positional row because C++ lacks array designators.
struct Pair { int x; int y; };
struct Frame { Pair rows[2]; int tail; };

int bad()
{
    Frame frame = {{{11, 13}, {17, 19}, {0, 29}}, 23}; //! error
    return frame.tail;
}
