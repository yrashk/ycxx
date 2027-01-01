// [dcl.enum] and [over.load]. The base and the enum select different overloads.
// EXIT: 0
enum Delta : short { Debt = -213 };
int classify(Delta d) { return d; }
int classify(short) { return 1; }
int main()
{
    if (classify(Debt) != -213) return 1;
    short n = -213;
    return classify(n) != 1;
}
