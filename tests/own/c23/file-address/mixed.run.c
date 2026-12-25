// N3096 6.2.1 and 6.6. Earlier declarators are visible at each initializer.
static int left = 3, *a = &left, right = 7, *b = {&right};
extern int left;
int *published = (&left);

int main(void) {
    if (a != published || b == published) return 1;
    if (*a != 3 || *b != 7) return 2;
    *published = 19;
    *b = 31;
    return left != 19 || right != 31 || *a != 19;
}
