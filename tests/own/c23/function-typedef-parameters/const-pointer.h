// N3096 6.7.6.1 and 6.7.6.3. Only the parameter object retains const.
typedef int Fn(int);
int transform(Fn, int);
int transform(Fn *const f, int x) { return f(x); }
int transform(int (*)(int), int);
int lower(int x) { return x - 11; }
int main(void) { return transform(lower, -6) != -17; }
