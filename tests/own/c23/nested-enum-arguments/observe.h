// N3096 6.5.3.4 and C++ [expr.sizeof]. The short enum result must not be promoted.
enum Delta : short { Back = -91 };
int visits;
enum Delta counted(enum Delta n)
{
    visits = visits + 1;
    return n;
}
int width(void) { return sizeof(counted(Back)); }
#ifndef __cplusplus
// N3096 6.5.1.1. The nominal enum matches before any promotion to int.
int kind(void) { return _Generic(counted(Back), enum Delta: 3, int: 4); }
#endif
int main(void)
{
    int bytes = sizeof(counted(Back));
#ifndef __cplusplus
    int selected = _Generic(counted(Back), short: 7, int: 8);
    if (selected != 7) return 1;
    if (kind() != 3) return 2;
#endif
    if (bytes != sizeof(short)) return 3;
    if (width() != sizeof(short)) return 4;
    if (visits != 0) return 5;
    if (counted(Back) != -91) return 6;
    return visits != 1;
}
