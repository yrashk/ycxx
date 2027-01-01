// [dcl.enum] and [basic.def.odr].
enum State : short { Idle, Active };
enum State : short mode = Idle; //! error
