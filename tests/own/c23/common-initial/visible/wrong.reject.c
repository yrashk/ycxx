// N3096 6.5.2.3p1. Common layout does not expose a sibling's member name.
int bad(void)
{
    union {
        struct { int kind; } header;
        struct { int tag; double price; } sale;
    } record;
    record.sale.tag = 5;
    return record.header.tag;
}
//! error[ycxx]@9:26
//! error[gcc]@9:25
//! error[clang]@9:26
