// [dcl.fct] and [dcl.link]. C linkage prevents overloading on element qualification.
struct Slot { int index; };
extern "C" int scan(Slot *);
extern "C" int scan(const Slot slots[]); //! error:16
