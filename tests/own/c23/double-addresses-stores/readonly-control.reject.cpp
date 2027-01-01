// [expr.assign]. The referenced double is const.
struct Row { int n; double d[1]; };
void bad(struct Row *p)
{
    const double *view = &p->d[0];
    *view = 42; //! error
}
