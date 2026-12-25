// [basic.lookup.elab] and [namespace.udir]. Both paths introduce the same class declaration.
namespace A { typedef struct T T; }
namespace B { using A::T; }
using namespace A;
using namespace B;

namespace C {
int T;
A::T *f(struct T *p) { return p; }
}
