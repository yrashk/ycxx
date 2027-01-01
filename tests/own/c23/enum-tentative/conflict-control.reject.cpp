// [dcl.enum], [basic.link] and [basic.start.static].
enum A : int { First };
enum B : int { Second };
enum A item;
extern enum B item; //! error
