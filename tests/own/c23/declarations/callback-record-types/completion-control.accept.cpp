// [dcl.fct] and [dcl.typedef]. Completion and top-level const preserve the signature.
struct Entry;
typedef int Visit(const Entry);
typedef int (*Visitor)(Entry);
struct Hooks { int (*report)(Entry); };
struct Entry { int key; };
extern "C" int install(Visit);
extern "C" int install(Visitor);
