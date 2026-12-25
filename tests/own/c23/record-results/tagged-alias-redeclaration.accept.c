// WG14 N3096 6.7p4 and 6.7.6.3p14.
typedef struct Reading { int coarse; long fine; } Reading;
typedef Reading ReadingAlias;

extern Reading sample(int selector);
extern ReadingAlias sample(int input);
