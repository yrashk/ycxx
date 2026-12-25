// N3220 6.2.3p1 and 6.7.1p4. Earlier declarations share the member name space.
struct R { int a; int b,a; }; //! error:25
