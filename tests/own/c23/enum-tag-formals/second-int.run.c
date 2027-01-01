// N3096 6.5.2.2 and 6.7.6.3. The second argument stays an independent int.
// EXIT: 0
enum Side { Left = -4, Right = 9 };
int below(enum Side, int);
int below(enum Side side, int limit) { return side < limit; }
int main(void)
{
    if (below(Left, 3) != 1) return 1;
    return below(Right, 3);
}
