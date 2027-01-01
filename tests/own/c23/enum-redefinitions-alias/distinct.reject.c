// N3096 6.7 and 6.7.8. A different tag cannot redefine the typedef to a different enum type.
enum State { Off = -1, On = 1 };
enum Mode { Low = -1, High = 1 };
typedef enum State Saved;
typedef enum Mode Saved;
//! error@5:19
