// [dcl.typedef] and [basic.lookup.elab]. The alias repeats the tag name.
typedef enum Signal : short { Off = 0, On } Signal;
typedef enum Signal Signal;
static_assert(sizeof(Signal) == sizeof(short));
static_assert(sizeof(enum Signal) == sizeof(Signal));
static_assert(On == 1);
