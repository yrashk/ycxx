// N3096 6.5.2.2, 6.5.2.4 and 6.7.10. [expr.post.incr], [dcl.init].
typedef int (*Poll)(void);
int read_value(void) { return 53; }
Poll choose(int key)
{
    if (key == 1) return read_value;
    return nullptr;
}

int main(void)
{
    int next = 1;
    int (*saved)() = choose(next++);
    if (next != 2) return 1;
    if (!saved) return 2;
    return saved() != 53;
}
