// [dcl.link]. C linkage prevents overloading on the enclosing union.
struct Item { int left; int right; };
union Input { Item item; int n; };
union Output { Item item; int n; };
extern "C" int submit(Input);
extern "C" int submit(Output value) { return value.n; } //! error:16
