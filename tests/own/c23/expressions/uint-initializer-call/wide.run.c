// N3220 6.2.1, 6.3.1.3, 6.5.12 and 6.7.11. The last initializer uses the local Offset.
// PEER: wide-observer.cpp
// EXIT: 0
enum { Offset = -3, Step = 7 };

unsigned long wide(void)
{
    unsigned int old = Offset, Offset = Step, current = Offset;
    unsigned int result = old ^ current;
    return result;
}
