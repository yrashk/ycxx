// [expr.ref] and [expr.ass]. The const receiver also prohibits assignment in C++.
typedef signed long Tick;
struct Stamp { Tick access; };
void bad(const Stamp *p, Tick time) {
    p->access = time; //! error
}
