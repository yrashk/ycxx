// N3096 6.5.2.3p4 and 6.5.16. The pointed-to object is const.
struct Box { int x; };
const struct Box *get(void);
void bad(void)
{
    get()->x = 7;
}
//! error[ycxx]@6:12
//! error[gcc]@6:14
//! error[clang]@6:14
