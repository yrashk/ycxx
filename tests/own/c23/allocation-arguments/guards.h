struct Pair { int x; int y; };
struct Pair *left;
struct Pair *right;
struct Pair *acquire(void);
void release(struct Pair *);

int copy(void)
{
    left = acquire();
    if (!left) return 1;
    right = acquire();
    if (!right) {
        release(left);
        return 2;
    }
    *left = *right;
    release(right);
    release(left);
    return 0;
}
