// N3096 6.2.1 and 6.5.2.3p6, [basic.scope.block], [class.mem.general].
int main(void)
{
    union {
        struct { int id; int seq; int code; } primary;
        struct { int kind; int order; double amount; } other;
    } row;
    row.primary.id = 7;
    row.primary.seq = 13;
    row.primary.code = 17;
    {
        union {
            struct { int token; } view;
            struct { int key; double rate; } update;
        } row;
        row.update.key = 61;
        row.update.rate = 2.5;
        if (row.view.token != 61) return 1;
        if (row.update.rate != 2.5) return 2;
    }
    if (row.other.kind != 7) return 3;
    if (row.other.order != 13) return 4;
    return row.primary.code != 17;
}
