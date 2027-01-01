// N3096 6.7, 6.7.6.2 and 6.7.10.
// EXIT: 0
struct Pair { int x; int y; } first = {11, 13}, second = {17, 19};
int main(void)
{
    if (first.y != 13) return 1;
    return second.y != 19;
}
