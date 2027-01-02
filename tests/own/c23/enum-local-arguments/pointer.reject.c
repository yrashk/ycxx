// N3096 6.5.2.2 and 6.5.16.1. An address cannot initialize an enum formal.
enum Depth : short { Lower = -781 };
int inspect(enum Depth);
int test(void)
{
    enum Depth value = Lower;
    return inspect(&value);
}
//! error@7:20
