// [expr.unary.op] and [expr.assign]. The fixed control also leaves the second element untouched.
// EXIT: 0
struct Row { int n; double d[1]; };
Row *s1;
Row *s2;

int main()
{
    Row first = {};
    Row second = {};
    s1 = &first;
    s2 = &second;
    double *dp;
    dp = &(s1->d[0]);
    *dp = 42;
    dp = &(s2->d[0]);
    return s1->d[0] != 42.;
}
