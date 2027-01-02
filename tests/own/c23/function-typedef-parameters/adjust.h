// N3096 6.2.1, 6.7.6.3p7 and 6.7.8. Fn is a function type, Pointer is already adjusted.
typedef int Fn(int);
typedef int (*Pointer)(int);
int apply(Fn, int);
int apply(Pointer, int);
int apply(Fn f, int n) { return f(n); }

int reverse(int (*)(int), int);
int reverse(Fn Fn, int n) { return Fn(n); }
int reverse(Fn, int);

int offset(int n) { return n + 6; }
int main(void)
{
    if (apply(offset, -15) != -9) return 1;
    return reverse(offset, 25) != 31;
}
