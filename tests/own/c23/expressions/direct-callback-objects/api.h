typedef int (*Operation)(int);
int raise_value(int);
int lower_value(int);

extern Operation first;
extern int (*const fixed)(int);
extern int (*last)(int);
extern int (*pending)(int);
extern int (*other)(int);
extern int (*absent)(int);

int apply_first(int);
int apply_fixed(int);
int apply_last(int);
