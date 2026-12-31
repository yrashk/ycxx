typedef int (*Check)(int);

int allow(Check cb, int value);
int fallback(Check cb, int value);
int probe(int value);
