// N3096 6.2.7 and 6.9.1. The declared result is initially int in both functions.
// EXIT: 0
enum Delta { Back = -7, Next = 11 };
int forward(int);
enum Delta forward(int n) { return n; }
int reverse(int n) { return n; }
enum Delta reverse(int);
int main(void)
{
    if (forward(Back) != -7) return 1;
    return reverse(11) != 11;
}
