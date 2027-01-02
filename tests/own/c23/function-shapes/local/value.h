// N3096 6.5.2.2, 6.5.16.1 and 6.7.10. [expr.call], [dcl.init].
int f(void) { return 47; }
int run(void)
{
    int (*p)();
    p = f;
    int x = p();
    return x;
}
int main(void) { return run() != 47; }
