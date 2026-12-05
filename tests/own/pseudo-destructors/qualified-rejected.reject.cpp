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
