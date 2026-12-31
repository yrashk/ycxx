typedef int (*Transform)(int);
int apply(Transform, int);
int reverse(int (*)(int), int);
int shadow(int value, int (*fn)(int value));
