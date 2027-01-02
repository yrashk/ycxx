// N3096 6.2.2 and 6.7.6.3. Block declarations precede external definitions.
// EXIT: 0
int main(void)
{
    int read_value(void), *locate(), (*slot)();
    slot = read_value;
    if (slot() != 31) return 1;
    return *locate() != 59;
}
int number = 59;
int read_value(void) { return 31; }
int *locate(void) { return &number; }
