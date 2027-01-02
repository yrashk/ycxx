// [intro.execution], [expr.ref], [expr.ass]. Access volatile scalar members.
// EXIT: 0
struct Meter { int value; };
union Sample { int first; int second; };
volatile Meter live = { 0 };
volatile Sample moving = { 0 };
const volatile Meter guarded = { 11 };

int main()
{
    if (live.value != 0) return 1;
    if (moving.first != 0) return 2;
    live.value = 19;
    moving.first = 31;
    if (live.value != 19) return 3;
    if (moving.first != 31) return 4;
    return guarded.value != 11;
}
