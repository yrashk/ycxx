// [dcl.typedef] and [dcl.link]. C linkage precludes a distinct overload.
union Left { int value; };
union Right { int value; };
typedef Right Alias;
extern "C" int consume(Left item);
extern "C" int consume(Alias item); //! error
