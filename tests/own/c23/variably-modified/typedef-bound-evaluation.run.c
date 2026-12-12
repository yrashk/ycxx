static int check_bound(int next) {
    const int before = next;
    typedef unsigned Row[next++];
    static Row *saved;

    if (next != before + 1 || saved != 0)
        return 1;
    const unsigned expected = (unsigned)before;
    next += 7;
    if (sizeof(Row) != expected * sizeof(unsigned))
        return 2;
    if (next != before + 8)
        return 3;

    int extent = before;
    if (alignof(unsigned[extent++]) != alignof(unsigned) || extent != before)
        return 4;
    if (sizeof(unsigned[extent++]) != expected * sizeof(unsigned) || extent != before + 1)
        return 5;
    return 0;
}

int main(void) {
    if (check_bound(3) != 0)
        return 1;
    if (check_bound(5) != 0)
        return 2;
    return 0;
}
