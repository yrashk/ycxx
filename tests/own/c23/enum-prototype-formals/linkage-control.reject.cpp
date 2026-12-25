// [dcl.link] and [dcl.enum]. C language linkage excludes overloads on the enum parameter.
typedef enum { Idle, Running } State;
extern "C" int inspect(State);
extern "C" int inspect(unsigned int); //! error:16
