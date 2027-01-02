// N3096 6.5.16. The target is a const-qualified double.
struct Entry { int key; const double score; };
extern struct Entry item;
void bad(void)
{
    item.score = 4.25;
}
//! error[ycxx]@6:10
//! error[gcc]@6:16
//! error[clang]@6:16
