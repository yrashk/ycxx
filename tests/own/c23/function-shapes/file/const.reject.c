// N3096 6.5.16. The linked object itself is const.
int ping(void);
extern int (*const locked)();
void bad(void)
{
    locked = ping;
}
//! error[ycxx]@6:5
//! error[gcc]@6:12
//! error[clang]@6:12
