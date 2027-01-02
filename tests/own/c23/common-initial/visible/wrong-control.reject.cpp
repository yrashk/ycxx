// C++ control for the corresponding constraint.
int bad(void)
{
    union {
        struct { int kind; } header;
        struct { int tag; double price; } sale;
    } record;
    record.sale.tag = 5;
    return record.header.tag;
}
//! error@9:26
