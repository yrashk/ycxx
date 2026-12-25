// [dcl.type.elab]. The alternate typedef does not introduce a class named Handle.
typedef struct Pending Handle;
int snapshot(struct Handle *); //! error
