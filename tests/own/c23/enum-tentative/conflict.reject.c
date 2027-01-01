// N3096 6.7.2.2p16 and 6.9.2.
enum A : int { First };
enum B : int { Second };
enum A item;
extern enum B item;
//! error@5:15
