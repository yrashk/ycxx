// `final` appears at most once in a class-head ([class.pre]/1, #1143).
template <class T> struct S final final {}; //! error
