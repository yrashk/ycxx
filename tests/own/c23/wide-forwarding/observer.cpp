// [dcl.link]. Distinct high bits on input and output detect narrowing in either direction.
struct Stream { int marker; };
static Stream live{17};
extern "C" unsigned long bound(Stream *, unsigned long);

extern "C" unsigned long limit(Stream *stream, unsigned long count) {
    if (stream == &live && count == 0x100000007UL) return 0x8000000000000003UL;
    if (stream == nullptr && count == 0x8000000000000003UL) return 0x100000007UL;
    return 0;
}

int main() {
    if (bound(&live, 0x100000007UL) != 0x8000000000000003UL) return 1;
    if (bound(nullptr, 0x8000000000000003UL) != 0x100000007UL) return 2;
    return live.marker != 17;
}
