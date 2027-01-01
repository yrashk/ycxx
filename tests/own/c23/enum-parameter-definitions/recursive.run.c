// N3096 6.2.7, 6.5.2.2 and 6.9.1. The mixed declaration is visible in the recursive call.
// EXIT: 0
enum Step { Finish = 0, Start = -9 };
int descend(enum Step);
int descend(int value)
{
    if (value == 0) return 17;
    return descend(0);
}
int main(void) { return descend(Start) != 17; }
