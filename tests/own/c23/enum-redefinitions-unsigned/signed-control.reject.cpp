// [dcl.link]. C linkage precludes an overload taking int.
enum State : unsigned int { Idle = 0, Busy = 7 };
typedef enum State Saved;
extern "C" int state(Saved);
extern "C" int state(int value) { return value; } //! error
