// [dcl.type.elab] and [class.pre]. The pointer refers to the previously declared non-union class.
// FLAGS: -pedantic-errors
struct End;
extern struct End *slot;
union End { int code; }; //! error
