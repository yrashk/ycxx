// N3096 6.3.2.1, 6.3.2.3 and 6.5.2.2.
// PEER: forwarding-provider.cpp
// PEER: driver.cpp
// EXIT: 0

typedef unsigned long Length;

int forward_bytes(unsigned char *out, Length *len, const unsigned char *in,
                  Length count);

int wrapper(unsigned char *out, Length *len, const unsigned char *in,
            Length count)
{
    return forward_bytes(out, len, in, count);
}
