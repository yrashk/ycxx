// [dcl.link] and [dcl.ptr]. Changing the pointee qualification changes the pointer type.
typedef struct Ticket Pass;
extern "C" {
extern const Pass *active;
extern struct Ticket *active; //! error
}
