// N3096 6.6 and 6.7.10. Block scope does not change static duration.
typedef int (*Poll)(void);
Poll choose(int);
void bad(void)
{
    static Poll p = choose(1);
}
//! error@6:21
