// N3096 6.2.1. The function has linkage but is no longer visible.
int bad(void)
{
    {
        int sample(void), *locate(), (*slot)();
    }
    return sample();
}
//! error@7:12
