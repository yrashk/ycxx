// N3096 6.2.7 and 6.7.6.3p7. The provider spells the function pointer explicitly.
int dispatch(int op(int), int);
int scale(int n) { return n * 3; }
int main(void) { return dispatch(scale, -11) != -33; }
