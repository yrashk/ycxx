// N3096 6.7.2.1 and 6.7.10. The tag remains visible after the first declarator.
// EXIT: 0
struct Pair { int x; int y; } item = {.y = 13};
extern struct Pair item;
struct Pair next = {17, 19};
int main(void)
{
    if (item.x != 0) return 1;
    if (item.y != 13) return 2;
    return next.x != 17;
}
