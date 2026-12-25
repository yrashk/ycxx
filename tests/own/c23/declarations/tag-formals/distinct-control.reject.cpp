// [dcl.link]. C linkage prevents overloading by record type.
struct Event { int code; };
struct Other { int code; };
using Packet = Other;
extern "C" int submit(Packet);
extern "C" int submit(struct Event); //! error
