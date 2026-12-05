// #1780 [class.virtual]/2: a virtual base's function overridden on two sides of a diamond has
// more than one final overrider in the class that joins them, unless that class overrides it.
struct A { int a; virtual int f(); virtual int g(); virtual ~A(); };
struct B : virtual A { int f() override; };
struct C : virtual A { int f() override; int g() override; };
struct D : B, C {}; //! error
struct E : B, C { int f() override; };
// `C::g` dominates `A::g` through the shared subobject: not ambiguous.
struct F : B, C { int f() override; };
int use(E& e, F& f) { return e.f() + f.g(); }
