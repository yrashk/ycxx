// N3220 6.7.7.2p1, 6.7.7.4p4-5,9 and 6.7.9p3. Each typedef names a pointer to a function.
typedef void (*Notify)(void);
typedef int (*Compare)(int left, int right);
typedef long (*Measure)(const char *, unsigned int);
