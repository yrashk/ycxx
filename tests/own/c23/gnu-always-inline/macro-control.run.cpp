// [cpp.replace] and [dcl.inline]. The prefix expands before the return type.
#define FORCE_INLINE inline __attribute__((__always_inline__))
static FORCE_INLINE int adjust(int x) {
    return x - 3;
}
int main() {
    return adjust(18) != 15;
}
