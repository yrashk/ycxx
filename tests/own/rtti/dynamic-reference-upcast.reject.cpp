// [expr.dynamic.cast] An upcast cannot discard qualifiers or select an inaccessible
// or ambiguous base.
struct Base {};
struct Public : Base {};
struct Hidden : private Base {};
struct Left : Base {};
struct Right : Base {};
struct Ambiguous : Left, Right {};

Base& discard_const(const Public& value) { return dynamic_cast<Base&>(value); } //! error
Base& inaccessible(Hidden& value) { return dynamic_cast<Base&>(value); } //! error
Base& ambiguous(Ambiguous& value) { return dynamic_cast<Base&>(value); } //! error
