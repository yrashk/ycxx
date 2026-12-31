typedef int (*Visit)(void *, int, void *);

int invoke(Visit, unsigned char *, unsigned long, void *);
int indirect(Visit, unsigned char *, unsigned long, void *);
