typedef int (*Transform)(int);
int invoke(Transform step, int x);
void send(Transform fn);
int named(int x);
int pass_null(void);
int is_null(Transform fn);
