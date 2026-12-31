// [dcl.link] and [dcl.enum]. C language linkage does not make the C++ types identical.
enum State { idle, running };
extern "C" int update(State *);
extern "C" int update(unsigned int *); //! error:16
