// [dcl.typedef]. A linkage name cannot supply the missing enum tag.
typedef enum { Stop, Go } Signal;
enum Signal read_signal(); //! error
