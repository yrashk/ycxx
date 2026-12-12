// [expr.typeid]/4, /5: the class of the operand's type, or of the type-id, shall be completely
// defined.
#include <typeinfo>
struct Incomplete;
extern Incomplete& object;
const std::type_info& by_type() { return typeid(Incomplete); } //! error
const std::type_info& by_reference() { return typeid(Incomplete&); } //! error
const std::type_info& by_expression() { return typeid(object); } //! error
