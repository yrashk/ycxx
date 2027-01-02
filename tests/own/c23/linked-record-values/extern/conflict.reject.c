// N3096 6.2.7 and 6.7. The same block declares a linked name with two distinct types.
struct Cell { int key; };
struct Other { int key; };
void bad(void)
{
    extern struct Cell published;
    extern struct Other published;
}
//! error@7:25
