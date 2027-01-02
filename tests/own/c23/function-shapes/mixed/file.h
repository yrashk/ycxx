// N3096 6.7.6.3. [dcl.ptr], [dcl.fct].
int read_value(void), *locate(), (*slot)();
int number = 61;
int read_value(void) { return 47; }
int *locate(void) { return &number; }
int main(void)
{
    slot = read_value;
    if (slot() != 47) return 1;
    return *locate() != 61;
}
