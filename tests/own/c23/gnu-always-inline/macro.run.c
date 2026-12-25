// N3220 6.10.5 and 6.7.5. One expansion supplies the GNU specifier and attribute.
#define FORCE_INLINE __inline__ __attribute__((__always_inline__))
static FORCE_INLINE int adjust(int x) {
    return x - 3;
}
int main(void) {
    return adjust(18) != 15;
}
