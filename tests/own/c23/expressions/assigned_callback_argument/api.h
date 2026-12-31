typedef int (*Transform)(int);

int forward(Transform, int);
int replace(Transform, int, int);
int skipped(Transform);
