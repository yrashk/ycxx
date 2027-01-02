// N3096 6.2.1 and 6.7. The same ordinary identifier cannot denote both.
void bad(void)
{
    int locate = 13;
    int sample(void), *locate(), (*slot)();
}
//! error@5:24
