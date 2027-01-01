// [basic.def.odr] and [expr.call]. Use a single class definition for both functions.
// EXIT: 0
struct Pair { int x; int y; };
int difference(Pair input) { return input.x - input.y; }

Pair exchange(Pair input)
{
    int delta = difference(input);
    return Pair{delta, 13};
}

int main()
{
    Pair input{41, -7};
    Pair result = exchange(input);
    return result.x != 48 || result.y != 13 || input.x != 41 || input.y != -7;
}
