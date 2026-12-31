typedef int (*Step)(int);
struct Handler { int tag; Step step; int bias; };

int advance(int);
