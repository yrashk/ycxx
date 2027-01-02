// N3096 6.3.2.1 and 6.7.10 permit this volatile source read in C.
struct Status { int n; };
extern volatile struct Status live;
int sample(void)
{
    struct Status local = live;
    return local.n;
}
