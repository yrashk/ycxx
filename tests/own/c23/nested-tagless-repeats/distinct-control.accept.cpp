// [class.name]. Each unnamed class definition gives a new type.
struct First { struct { int x; } w; };
struct Second { struct { int x; } w; };
static_assert(!__is_same(decltype(First::w), decltype(Second::w)));
