// N3096 6.3.2.1 and 6.5.16. A const member prevents whole-object assignment.
struct Stamp { int value; const int version; };
struct Stamp current = { 1, 3 };
struct Stamp next = { 2, 7 };
void bad(void)
{
    current = next;
}
//! error@7:13
