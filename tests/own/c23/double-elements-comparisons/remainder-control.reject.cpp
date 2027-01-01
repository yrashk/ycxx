// [expr.mul]. A floating operand cannot participate in remainder.
struct Row { double d[2]; };
int bad(Row *p)
{
    return p->d[0] % 2; //! error
}
