// N3096 6.3.1.3p2 and 6.5.4. The targets have eight-bit bytes and 32-bit unsigned int.
typedef unsigned char Byte;
typedef unsigned long long Wide;
enum {
    Promoted = (Byte)255 + 1,
    Narrowed = (Byte)(255 + 1),
    Nested = (unsigned int)(Wide)-1 + 2U,
    Upper = (Wide)(unsigned int)-1 >> 31,
    Wrapped = (unsigned short)-1 + 1
};
static_assert(Promoted == 256 && Narrowed == 0);
static_assert(Nested == 1 && Upper == 1 && Wrapped == 65536);
