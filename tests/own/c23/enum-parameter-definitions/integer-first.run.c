// N3096 6.2.7 and 6.9.1. A later enum declaration can be either a prototype or a definition.
// EXIT: 0
enum Delta { Back = -7, Next = 11 };
int forward(int);
int forward(enum Delta n) { return n; }
int reverse(int n) { return n; }
int reverse(enum Delta);
int main(void)
{
    if (forward(-7) != -7) return 1;
    return reverse(Next) != 11;
}
