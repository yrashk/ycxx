// N3096 6.3.2.3 and 6.7.10. [conv.ptr], [conv.bool].
typedef int (*Poll)(void);
int read_value(void) { return 17; }
int (*choose(int enabled))(void)
{
    if (enabled) return read_value;
    return nullptr;
}

int main(void)
{
    Poll saved = choose(0);
    if (saved) return 1;
    return 0;
}
