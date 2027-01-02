// N3096 6.7.6.3. An empty list does not accept one argument.
int sample(int);
void bad(void)
{
    int sample(), *locate(), (*slot)();
}
//! error@5:9
