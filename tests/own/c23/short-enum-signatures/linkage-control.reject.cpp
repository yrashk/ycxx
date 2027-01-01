// [dcl.link] and [dcl.enum]. C linkage excludes the second overload.
enum Delta : short { Debt = -213 };
extern "C" int classify(Delta);
extern "C" int classify(short); //! error
