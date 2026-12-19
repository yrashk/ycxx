// N3096 6.7p3 and 6.7.8. The same type may be named again in this block.
int main(void) {
    typedef unsigned short Word, Count;
    typedef Word Index;
    typedef Count Word;
    typedef const Index Limit;
    Limit end = 3;
    Word value = (Index)-1;
    if (sizeof(Word) != 2 || sizeof end != 2) return 1;
    if (value != 65535) return 2;
    Count next = value + end;
    return next != 2;
}
