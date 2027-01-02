// [basic.link], [dcl.fct]. Namespace redeclarations retain internal linkage.
// EXIT: 0
static int number = 89;
static int sample() { return 23; }
static int *locate() { return &number; }

int sample(void);
int *locate(void);

int main()
{
    int (*slot)();
    slot = sample;
    if ((*slot)() != 23) return 1;
    return *locate() != 89;
}
