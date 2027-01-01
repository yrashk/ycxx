// [over.load]. In C++ the two declarations name separate overloads.
// EXIT: 0
enum Delta { Back = -7, Next = 11 };
int echo(enum Delta value) { return value; }
int echo(int value) { return value + 1; }
int main()
{
    if (echo(Back) != -7) return 1;
    return echo(13) != 14;
}
