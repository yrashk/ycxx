// [dcl.type.elab]. The class cannot be named as an enumeration.
struct State { int code; };
typedef enum State Saved; //! error
