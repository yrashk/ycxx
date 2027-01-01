// [dcl.pre]. The condition requires a runtime read.
enum Mode : int { Off, On };
extern Mode state;
static_assert(state); //! error
