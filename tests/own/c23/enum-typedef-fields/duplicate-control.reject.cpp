// [class.mem]. A qualifier cannot introduce a second member of the same name.
typedef enum { gate_closed = -1, gate_open = 1 } Gate;
struct Valve {
    Gate inlet;
    volatile Gate inlet; //! error:19
};
