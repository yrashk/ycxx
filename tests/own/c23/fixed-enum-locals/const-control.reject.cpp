// [expr.ass]. Const qualification survives the typedef.
enum Flag : int { Off, On };
typedef enum Flag State;
void change()
{
    const State flag = Off;
    flag = On; //! error
}
