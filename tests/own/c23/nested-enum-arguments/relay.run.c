// N3096 6.5.2.2 and 6.8.6.4. Forward a negative int enum through both calls.
// EXIT: 0
enum Count : int { Debt = -369 };
enum Count relay(enum Count value) { return value; }
int observe(enum Count n) { return n; }
int main(void)
{
    const enum Count current = Debt;
    return observe(relay(current)) != -369;
}
