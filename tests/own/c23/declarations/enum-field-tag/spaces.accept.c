// N3220 6.2.3 and 6.7.3.4. Lookup after enum bypasses the ordinary and member names.
typedef int State;
enum State { Idle = 1, Busy = 4 };
struct Session {
    enum State State;
    enum State Idle;
};
