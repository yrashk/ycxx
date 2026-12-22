// [dcl.type.elab]. A same-name typedef cannot turn a union into a struct.
typedef union Slot Slot;
int inspect(struct Slot *); //! error
