typedef int (*Compare)(const int *, const int *);
typedef int (*Change)(int *);

int compare_locals(Compare cmp, int a, int b);
int compare_pointers(Compare cmp, int *a, const int *b);
int compare_null(Compare cmp, const int *b);
int change_local(Change change, int initial);
