// N3096 6.2.1 and 6.7.10. A nested name hides the linked object only in its block.
// EXIT: 0
struct Entry { int key; };
struct Entry seed = { 37 };
int main(void)
{
    struct Entry copy = seed;
    if (copy.key != 37) return 1;
    {
        struct Entry seed = { -41 };
        copy = seed;
        if (copy.key != -41) return 2;
    }
    copy = seed;
    return copy.key != 37;
}
