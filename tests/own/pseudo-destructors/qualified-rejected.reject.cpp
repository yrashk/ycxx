// The type before and after '~' must agree with each other and the receiver.
struct Types {
  using Int = int;
  using Long = long;
};
void mismatch(int* object) {
  object->Types::Int::~Long();  //! error
  object->Types::Long::~Long(); //! error
}

struct Base { ~Base(); };
struct Other { ~Other(); };
struct Hidden : private Base {};
struct Left : Base {};
struct Right : Base {};
struct Ambiguous : Left, Right {};
void class_mismatch(Base* object, Hidden* hidden, Ambiguous* ambiguous) {
  object->Other::~Other(); //! error
  hidden->Base::~Base(); //! error
  ambiguous->Base::~Base(); //! error
}

struct Protected {
protected:
  ~Protected() {}
};
struct More;
struct Sibling;
struct Derived : Protected {
  void accepted(Derived*, More*);
  void rejected(Protected*, Sibling*);
  friend void friend_call(More*);
};
struct More : Derived {};
struct Sibling : Protected {};

void Derived::accepted(Derived* derived, More* more) {
  derived->Protected::~Protected();
  more->Protected::~Protected();
}
void friend_call(More* more) { more->Protected::~Protected(); }

void Derived::rejected(Protected* base, Sibling* sibling) {
  base->Protected::~Protected(); //! error
  sibling->Protected::~Protected(); //! error
}

namespace LeftTypes { using Alias = Base; }
namespace RightTypes { using Alias = Other; }
namespace Imported {
using namespace LeftTypes;
using namespace RightTypes;
using Scope = Base;
}
void ambiguous_namespace(Base* base, Other* other) {
  base->Imported::Alias::~Alias(); //! error
  other->Imported::Alias::~Alias(); //! error
  base->Imported::Scope::~Alias(); //! error
}

namespace ScalarFirst { using Name = int; }
namespace ScalarSecond { using Name = long; }
namespace Unqualified {
using namespace ScalarFirst;
using namespace ScalarSecond;
using Int = int;
using Long = long;
void ambiguous_terminal(int* first, long* second) {
  first->Int::~Name(); //! error
  second->Long::~Name(); //! error
}
}
