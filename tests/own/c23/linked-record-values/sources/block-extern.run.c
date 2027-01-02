// N3096 6.2.2 and 6.7.10. Block extern and the later definition name one object.
// EXIT: 0
struct Cell { int n; };
int read_cell(void)
{
    extern struct Cell node;
    struct Cell value = node;
    return value.n;
}
struct Cell node = { 127 };
int main(void) { return read_cell() != 127; }
