// N3096 6.5.2.3p6 and p9, [class.mem.general] and [class.union].
// Only the first int is common to every view.
int main(void)
{
    union {
        struct { int kind; } header;
        struct { int category; int count; } small;
        struct { int tag; double price; } sale;
    } record;
    record.sale.tag = 37;
    record.sale.price = 3.125;
    if (record.header.kind != 37) return 1;
    if (record.small.category != 37) return 2;
    if (record.sale.price != 3.125) return 3;
    record.small.category = 53;
    record.small.count = 19;
    if (record.header.kind != 53) return 4;
    if (record.sale.tag != 53) return 5;
    return record.small.count != 19;
}
