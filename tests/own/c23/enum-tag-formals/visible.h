enum Direction { West = -7, East = 5 };
enum Mode : int { Idle = 13, Active = 17 };

int heading(enum Direction);
int heading(enum Direction value) { return value; }
int state(const enum Mode value) { return value; }
int state(enum Mode);

int main(void)
{
    if (heading(West) != -7) return 1;
    if (heading(East) != 5) return 2;
    return state(Active) != 17;
}
