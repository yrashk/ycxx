// [dcl.enum] and [expr.call]. A single definition supplies both named arguments in C++.
// EXIT: 0
enum Level { Low = 3, High = 19 };
typedef enum Level Saved;
int read_level(Saved);
int early() { return read_level(Low); }
int read_level(enum Level value) { return value; }

int main()
{
    if (early() != 3) return 1;
    return read_level(High) != 19;
}
