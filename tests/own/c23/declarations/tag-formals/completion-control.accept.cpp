// [dcl.fct] and [dcl.type.elab]. A parameter name hides the class name for ordinary lookup.
struct Event;
extern "C" int combine(int Event, struct Event item);
using Packet = Event;
struct Event { int code; };
extern "C" int combine(int, const Packet);
