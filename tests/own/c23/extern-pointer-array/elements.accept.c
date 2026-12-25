// N3096 6.7.6.1-2. The array elements are pointers even for void targets.
typedef long long Count;
extern Count *numbers[3];
extern signed long long *numbers[1 + 2];
extern bool *flags[2];
extern unsigned char *bytes[2];
extern const char *names[2];
extern void *handles[2];
extern const void *const views[2];
