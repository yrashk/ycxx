// [basic.lookup.general] and [namespace.udir]. Neither nominated namespace takes precedence.
namespace A { struct T; }
namespace B { typedef struct T T; }
using namespace A;
using namespace B;

namespace C {
B::T *f(struct T *p) { return p; } //! error
}
