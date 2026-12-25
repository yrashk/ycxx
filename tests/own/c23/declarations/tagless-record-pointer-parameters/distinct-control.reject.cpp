// [dcl.link]. Distinct class types cannot overload this name with C linkage.
typedef struct { int shift; } Phase;
typedef struct { int shift; } State;
extern "C" int parse(const Phase *);
extern "C" int parse(const State *); //! error
