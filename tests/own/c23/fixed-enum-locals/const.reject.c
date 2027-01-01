// N3096 6.5.16. A const enum object is not a modifiable lvalue.
enum Flag : int { Off, On };
void change(void)
{
    const enum Flag flag = Off;
    flag = On;
}
//! error@6:10
//! error[ycxx]@6:5
