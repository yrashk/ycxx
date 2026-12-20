// [dcl.link]. Inspect the first element through both exported names.
extern "C" {
int numbers[2] = {11, 17};
extern int *published;

int observe() {
    if (published != numbers || numbers[1] != 17) return -1;
    int old = numbers[0];
    numbers[0] = 31;
    return old;
}
}
