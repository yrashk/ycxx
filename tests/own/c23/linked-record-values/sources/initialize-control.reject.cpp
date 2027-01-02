// [dcl.init]. These two aggregate types have no converting constructor.
struct Point { int x; };
struct Value { int x; };
Value seed = { 5 };
int bad()
{
    Point p = seed; //! error
    return p.x;
}
