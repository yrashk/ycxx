// [expr.call] and [conv.qual]. The third argument points to const data.
typedef unsigned long Length;
int forward_bytes(unsigned char *, Length *, unsigned char *, Length);
int wrapper(unsigned char *out, Length *len, const unsigned char *in, Length count) {
    return forward_bytes(out, len, in, count); //! error
}
