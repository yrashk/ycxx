// [dcl.link] and [dcl.fct]. C linkage disallows overloading on callback arity.
extern "C" int record(int (*)(int, int));
extern "C" int record(int (*)(int)); //! error:16
