// N3096 6.3.2.1 and 6.5.16.1. [conv.func], [expr.ass].
int (*current)();
int first(void) { return 19; }
int second(void) { return 31; }
int main(void)
{
    current = first;
    if (current() != 19) return 1;
    current = nullptr;
    if (current) return 2;
    current = &second;
    return current() != 31;
}
