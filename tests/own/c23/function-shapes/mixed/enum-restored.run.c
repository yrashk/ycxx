// N3096 6.2.1 and 6.7.10. Only the placement of the block boundary changes.
// EXIT: 0
enum { pick = 7 };
int main(void)
{
    {
        int pick(void);
    }
    static int n = pick;
    return n != 7;
}
