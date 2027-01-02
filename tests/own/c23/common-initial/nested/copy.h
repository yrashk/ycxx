// N3096 6.7.2.3 and 6.5.16.1, [class.copy.assign].
// Both row members have the type introduced by the same definition.
int main(void)
{
    struct Frame {
        int before;
        struct { int key; int code; } row;
        int after;
    };
    struct Frame source;
    struct Frame target;
    source.before = 3;
    source.row.key = 11;
    source.row.code = 17;
    source.after = 5;
    target.before = 23;
    target.row.key = 29;
    target.row.code = 31;
    target.after = 37;

    target.row = source.row;
    if (target.row.key != 11) return 1;
    if (target.row.code != 17) return 2;
    source.row.key = 41;
    target.row.code = 43;
    if (target.row.key != 11) return 3;
    if (source.row.code != 17) return 4;
    if (source.row.key != 41) return 5;
    if (target.row.code != 43) return 6;
    if (target.before != 23) return 7;
    return target.after != 37;
}
