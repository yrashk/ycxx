// N3096 6.6p8,17. A skipped division is never evaluated.
enum { Off, On, Left = On || 3 / Off, Right = Off && 3 / Off };
enum { Selected = Left ? 19 : (3 / Right) };
static_assert(Left == 1 && Right == 0 && Selected == 19);
