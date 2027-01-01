// N3096 6.7.2.2p18, 6.7.10 and 6.9.2.
enum State : int { Idle, Active };
enum State mode = Idle;
enum State mode = Active;
//! error@4:12
