// [basic.lookup.elab] and [namespace.udir]. Ignoring the object leaves two distinct classes.
namespace A { struct T; }
namespace B { typedef struct T T; }
using namespace A;
using namespace B;

namespace C {
int T;
B::T *f(struct T *p) { return p; } //! error
}
