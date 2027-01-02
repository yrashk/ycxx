// N3096 6.7.6.3p7. Abstract callback types adjust before comparison.
int apply(int (int), int);
int apply(int (*f)(int), int n) { return f(n); }
int sample(int (void), int);
int sample(int (*read)(void), int use)
{
    if (use) return read();
    return 0;
}
int square(int n) { return n * n; }
int read_value(void) { return -17; }
int main(void)
{
    if (apply(square, 7) != 49) return 1;
    return sample(read_value, 1) != -17;
}
