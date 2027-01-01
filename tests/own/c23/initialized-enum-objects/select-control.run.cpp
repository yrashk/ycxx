// [over.match] and [expr.sizeof]. The enum overload wins before promotion.
// EXIT: 0
enum Drift : short { Behind = -23, Ahead = 41 };
enum Drift lag = Behind;
typedef enum Drift Offset;
static_assert(sizeof(lag) == sizeof(short));
int pick(Offset) { return 3; }
int pick(int) { return 2; }
int inside(int lag) { return pick(lag); }
int main()
{
    if (inside(0) != 2) return 1;
    return pick(lag) != 3;
}
