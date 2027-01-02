// N3096 6.2.2 and 6.7.10. Both block declarations refer to the visible definition.
// EXIT: 0
struct Cell { int key; };
struct Cell published = { -71 };
int main(void)
{
    extern struct Cell published;
    extern struct Cell published;
    struct Cell copy = published;
    return copy.key != -71;
}
