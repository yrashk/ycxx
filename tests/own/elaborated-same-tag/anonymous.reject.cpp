// [dcl.type.elab] and [dcl.typedef]. A typedef for linkage does not give the class a tag.
typedef struct { int code; } Ticket;
int inspect(struct Ticket *); //! error
