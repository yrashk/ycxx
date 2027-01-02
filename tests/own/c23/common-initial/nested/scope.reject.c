// N3096 6.2.1. The automatic object belongs to the inner block.
int bad(void)
{
    {
        union { struct { int key; } row; } value;
        value.row.key = 2;
    }
    return value.row.key;
}
//! error@8:12
