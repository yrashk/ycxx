// [dcl.type.elab]. The typedef differs from the tag.
typedef enum State { Stopped, Running } Status;
enum Status inspect(); //! error
