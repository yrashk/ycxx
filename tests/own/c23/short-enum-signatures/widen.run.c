// N3096 6.3.1.1, 6.5.2.2 and 6.8.6.4. The int result exposes the sign of the argument.
// EXIT: 0
enum Delta : short { Floor = -32768, Back = -317, Ahead = 411 };
int widen(enum Delta);
int widen(enum Delta step) { return step; }
int main(void)
{
    if (widen(Floor) != -32768) return 1;
    if (widen(Back) != -317) return 2;
    return widen(Ahead) != 411;
}
