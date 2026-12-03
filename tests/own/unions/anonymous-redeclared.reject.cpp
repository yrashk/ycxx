// #1747: [class.union.anon]/1: an anonymous union's member names are declared in the
// enclosing class's scope, so they conflict with its other members.
struct Before { int a; union { int a; }; }; //! error
struct Between { union { int a; }; union { long a; }; }; //! error
struct After { union { int a; }; int a; }; //! error
// Each member-declaration of an anonymous union defines public non-static data members.
struct Private { union { private: int x; }; }; //! error
// [class.base.init]/3, /5: one mem-initializer per member, one variant member per union.
struct Twice { union { int x; }; Twice() : x(1), x(2) {} }; //! error
struct Both { union { int x; char c; }; Both() : x(1), c(2) {} }; //! error
