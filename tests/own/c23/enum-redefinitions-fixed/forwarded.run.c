// N3096 6.7.2.2 and 6.7.2.3p6. Each declaration spells the same underlying type.
// EXIT: 0
enum Code : int;
enum Code : signed int { Back = -1, Next = 1 };
int before(void) { return Back; }
enum Code : int;
enum Code : signed { Next = 1, Back = -1 };

int main(void)
{
    if (before() != -1) return 1;
    return Next != 1;
}
