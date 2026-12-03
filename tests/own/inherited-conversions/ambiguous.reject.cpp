// [class.member.lookup]/6: different conversion functions to one type found in distinct bases
// are ambiguous. [class.access.base]: one inherited through a private base is not accessible.
// [over.match.copy]: copy-initialization does not consider an inherited explicit one.
struct A { operator int() const { return 1; } };
struct B { operator int() const { return 2; } };
struct AB : A, B {};
int ab = AB{}; //! error

struct V { explicit operator bool() const { return true; } };

struct P : private V {};
bool p(const P& x) { return !x; } //! error

struct E : V {};
bool e = E{}; //! error
