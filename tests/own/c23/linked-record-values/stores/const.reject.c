// N3096 6.5.16. The linked destination is read-only.
union Cell { int n; };
const union Cell frozen = { 11 };
void bad(void)
{
    union Cell local = { 23 };
    frozen = local;
}
//! error@7:12
