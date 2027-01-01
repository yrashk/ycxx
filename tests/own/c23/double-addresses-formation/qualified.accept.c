// N3096 6.5.2.3 and 6.5.3.2. The address retains const even with a flexible member.
struct Packet { int n; double d[]; };
int project(const struct Packet *p)
{
    const double *view = &(p->d[0]);
    return view == 0;
}
