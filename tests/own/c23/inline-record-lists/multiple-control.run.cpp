// [dcl.decl] and [dcl.array].
// EXIT: 0
struct Pair { int x; int y; } first = {11, 13}, second = {17, 19};
int main(void)
{
    if (first.y != 13) return 1;
    return second.y != 19;
}
