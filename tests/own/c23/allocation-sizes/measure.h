struct Prefix { int count; int flags; };

unsigned long bytes(void) { return sizeof(struct Prefix) + 3 * sizeof(double); }
unsigned long single(void) { return sizeof(float); }
unsigned long extended(void) { return sizeof(long double); }
unsigned long alignment(void) { return alignof(double); }
