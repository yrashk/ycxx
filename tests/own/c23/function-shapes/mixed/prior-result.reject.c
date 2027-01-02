// N3096 6.2.7 and 6.7.6.3. The second function changes its result.
int locate(void);
void bad(void)
{
    int sample(void), *locate(), (*slot)();
}
//! error@5:24
