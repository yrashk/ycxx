// N3096 6.2.1 and 6.5.3.4. A parameter hides the typedef, leaving the tag visible.
// EXIT: 0
enum Segment : unsigned short;
typedef enum Segment Index;
enum Tick : long;
typedef enum Tick Clock;
int widths(void) { return sizeof(Index) == sizeof(unsigned short) && sizeof(Clock) == sizeof(long); }
int hidden(int Index) { return sizeof(Index) == sizeof(int) && sizeof(enum Segment) == sizeof(unsigned short); }
int main(void)
{
    if (hidden(1) != 1) return 1;
    return widths() != 1;
}
