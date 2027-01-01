// N3096 6.2.7 and 6.7.2.3p7. Implicit successors and equal-valued names survive reordering.
// EXIT: 0
enum Signal { Low = -1, Idle, Ready, Alias = 1 };
int before(void) { return Ready; }

enum Signal { Alias = 1, Ready = 1, Idle = 0, Low = -1 };
int after(void) { return Alias; }

int main(void)
{
    if (before() != 1 || after() != 1) return 1;
    if (Idle != 0) return 2;
    return Low != -1;
}
