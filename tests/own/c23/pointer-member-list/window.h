typedef unsigned char Octet;
struct Window {
    unsigned char tag;
    const Octet *const first, *volatile last;
    unsigned char end;
};
