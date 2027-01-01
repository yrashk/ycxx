// [dcl.enum], [basic.link] and [basic.start.static].
enum State : int;
extern unsigned int slot;
extern enum State slot; //! error
