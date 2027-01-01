// [dcl.enum] and [dcl.link]. Use matching declared and defined C linkage types in C++.
// EXIT: 0
enum Code : int { Back = -7, Next = 11 };
extern "C" Code echo(Code);
extern "C" Code echo(Code value) { return value; }
int main()
{
    if (echo(Back) != -7) return 1;
    return echo(Next) != 11;
}
