// [class.copy.assign]. A const object cannot be assigned through its implicit operator.
union Cell { int n; };
const Cell frozen = { 11 };
void bad()
{
    Cell local = { 23 };
    frozen = local; //! error
}
