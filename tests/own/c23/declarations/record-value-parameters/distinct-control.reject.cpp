// [dcl.link]. Two functions with C linkage and the same name cannot overload.
struct GroveSettings { int flags; };
struct GroveOther { int flags; };
extern "C" int acquire(GroveSettings);
extern "C" int acquire(GroveOther); //! error
