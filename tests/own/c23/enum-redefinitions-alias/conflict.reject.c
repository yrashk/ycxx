// N3096 6.2.3 and 6.7.8. The enumerator already occupies the ordinary name.
enum State { Saved = -1, On = 1 };
typedef enum State Saved;
//! error@3:20
