// N3096 6.7.6.1p1-2. The qualifiers apply to pointer objects.
typedef int Check(int);
struct Hooks {
    Check *const start;
    Check *volatile retry;
    Check *const volatile finish;
};
