// N3096 6.5.16. The referenced double is not a modifiable lvalue.
struct Row { int n; double d[1]; };
void bad(struct Row *p)
{
    const double *view = &p->d[0];
    *view = 42;
}
//! error@6:11
