// [expr.sub] and [expr.eq]. Use the complete elements of the two fixed C++ equivalents.
// EXIT: 0
struct Eight { int n; double d[8]; };
struct Five { int n; double d[5]; };
Eight *s1;
Five *s2;

int main()
{
    Eight first = {};
    Five second = {};
    s1 = &first;
    s2 = &second;
    s1->d[7] = 8.;
    s2->d[4] = 5.;
    return s1->d[7] != 8. || s2->d[4] != 5.;
}
