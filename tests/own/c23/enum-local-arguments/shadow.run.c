// N3096 6.2.1 and 6.5.2.2. The matching local shadows the file object only in its block.
// EXIT: 0
enum Depth : int { Lower = -781, Upper = 903 };
enum Depth limit = Lower;
int inspect(enum Depth value) { return value; }
int main(void)
{
    enum Depth point = limit;
    {
        const enum Depth limit = Upper;
        if (inspect(limit) != 903) return 1;
    }
    return inspect(point) != -781;
}
