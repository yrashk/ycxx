// N3096 6.5.2.2, 6.7.2.2, 6.7.6.3 and 6.8.6.4.
// EXIT: 0
enum Count : short;
typedef enum Count Input;
Input transfer(enum Count);
typedef enum Count : short { Bottom = -32768, Debt = -213, Credit = 306, Top = 32767 } Output;
enum Count transfer(Output);
Output transfer(Input n) { return n; }
int main(void)
{
    if (transfer(Bottom) != -32768) return 1;
    if (transfer(Debt) != -213) return 2;
    if (transfer(Credit) != 306) return 3;
    return transfer(Top) != 32767;
}
