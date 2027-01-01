// N3096 6.5.16 and 6.9.1. The definition's parameter object retains const.
enum Mode : int { Idle = 13, Active = 17 };
int state(enum Mode);
int state(const enum Mode value)
{
    value = Idle; //! error
    return value;
}
