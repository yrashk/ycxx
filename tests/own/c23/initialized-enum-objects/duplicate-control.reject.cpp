// [dcl.enum] and [basic.def.odr].
enum State : int { Idle, Active };
enum State mode = Idle;
enum State mode = Active; //! error
