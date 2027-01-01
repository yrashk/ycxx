// [dcl.typedef]. A typedef naming the enum cannot be redeclared to name int.
enum State : unsigned int { Idle = 0, Busy = 7 };
typedef enum State Saved;
typedef int Saved; //! error
