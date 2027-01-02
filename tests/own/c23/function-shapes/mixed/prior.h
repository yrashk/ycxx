// N3096 6.2.2p4-5 and 6.7.6.3p15, [basic.link], [dcl.fct].
static int number = 89;
static int sample(void) { return 23; }
static int *locate(void) { return &number; }

int main(void)
{
#ifdef __cplusplus
    int sample(void), *locate(void), (*slot)();
    int *locate(void), sample(void);
#else
    int sample(void), *locate(), (*slot)();
    int *locate(void), sample();
#endif
    slot = sample;
    if ((*slot)() != 23) return 1;
    return *locate() != 89;
}
