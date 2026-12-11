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

// The two Branch subobjects each override the same nearly empty virtual base's function.
struct EmptyRoot { virtual void f(); };
struct Branch : virtual EmptyRoot { void f() override; };
struct Left : Branch {};
struct Right : Branch {};
struct SharedRoot : Left, Right {}; //! error
struct Unified : Left, Right { void f() override; };

// Each nonvirtual Root subobject has its own final overrider.
struct NonVirtualLeft : EmptyRoot { void f() override; };
struct NonVirtualRight : EmptyRoot { void f() override; };
struct SeparateRoots : NonVirtualLeft, NonVirtualRight {};
