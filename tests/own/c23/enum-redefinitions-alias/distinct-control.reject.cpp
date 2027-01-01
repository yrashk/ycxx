// [dcl.typedef]. The second typedef would change the type named by Saved.
enum State { Off = -1, On = 1 };
enum Mode { Low = -1, High = 1 };
typedef enum State Saved;
typedef enum Mode Saved; //! error
