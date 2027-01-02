// N3096 6.7.2.1 and 6.5.2.3, [class.mem.general], [class.union].
int main(void)
{
    struct {
        int before;
        union {
            int single;
            struct { int key; int code; } pair;
        } middle;
        int after;
    } frame;
    frame.before = 11;
    frame.after = 23;
    frame.middle.pair.key = 47;
    frame.middle.pair.code = 59;
    if (frame.before != 11) return 1;
    if (frame.after != 23) return 2;
    if (frame.middle.pair.key != 47) return 3;
    return frame.middle.pair.code != 59;
}
