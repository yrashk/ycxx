// N3096 6.2.1 and 6.5.2.2. After scope exit pick names the enumerator again.
enum { pick = 7 };
int bad(void)
{
    {
        int pick(void);
    }
    return pick();
}
//! error[ycxx]@8:12
//! error[gcc]@8:12
//! error[clang]@8:16
