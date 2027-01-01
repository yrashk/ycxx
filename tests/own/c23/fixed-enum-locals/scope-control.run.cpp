// [basic.scope.block] and [expr.sizeof].
// EXIT: 0
enum Span : short { Floor = -32768 };
enum Sign : int { Down = -503 };
int main()
{
    const Span point = Floor;
    {
        Sign point = Down;
        if (point != -503) return 1;
    }
    if (sizeof(point) != sizeof(short)) return 2;
    return point != -32768;
}
