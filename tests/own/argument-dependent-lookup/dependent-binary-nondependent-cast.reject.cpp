// #3738: a cast to a type that is not dependent is not type-dependent ([temp.dep.expr]/3), so the
// operator is not a dependent call and finds no operator declared after the template
// ([temp.dep.candidate], [temp.res.general]).
namespace assoc { struct C { int member; }; }
template <class T> int f(T t) { return static_cast<const assoc::C&>(t) == static_cast<const assoc::C&>(t); } //! error
namespace assoc { bool operator==(const C&, const C&); }
int use() { return f(assoc::C{1}); }
