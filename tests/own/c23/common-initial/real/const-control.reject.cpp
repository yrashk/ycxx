// C++ control for the corresponding constraint.
struct Entry { int key; const double score; };
extern struct Entry item;
void bad(void)
{
    item.score = 4.25;
}
//! error@6:16
