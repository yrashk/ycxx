// N3220 6.2.1, 6.3.1.3 and 6.7.11. The middle declarator hides the enumerator for the last one.
// EXIT: 0
typedef unsigned int Count;
enum { Offset = -3, Step = 7 };

int main(void)
{
    Count old = Offset, Offset = Step, current = Offset;
    unsigned int wrapped = old + 3U;
    if (wrapped) return 1;
    if (current != 7U) return 2;
    return old == current;
}
