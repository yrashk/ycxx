static int matches(const struct Packet *p, int head, int a, int b, int c, int end)
{
    return p->head == head && p->buf[0] == a && p->buf[1] == b && p->buf[2] == c && p->end == end;
}

int main(void)
{
    if (!matches(&partial, 0, 11, 13, 0, 17)) return 1;
    if (!matches(&onward, 0, 0, 19, 23, 29)) return 2;
    if (!matches(&flat, 31, 37, 41, 43, 47)) return 3;
    if (!matches(&replaced, 0, 67, 0, 0, 71)) return 4;
    if (!matches(&patched, 0, 73, 89, 83, 97)) return 5;
    if (packed.bytes[0] != 127 || packed.bytes[1] != 0) return 6;
    return packed.bytes[2] != 211 || packed.bytes[3] != 251 || packed.code != 103;
}
