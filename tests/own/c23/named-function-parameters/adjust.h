// N3096 6.2.1 and 6.7.6.3p7. The inner x expires before the outer x.
int apply(int (*)(int), int);
int apply(int f(int x), int x) { return f(x); }

int reverse(int f(int), int x);
int reverse(int (*fn)(int), int n) { return fn(n); }

int shift(int n) { return n - 5; }
int main(void)
{
    if (apply(shift, -12) != -17) return 1;
    return reverse(shift, 25) != 20;
}
