// [dcl.enum], [basic.link] and [basic.start.static].
enum State : int;
extern enum State *slot;
extern int *slot; //! error
