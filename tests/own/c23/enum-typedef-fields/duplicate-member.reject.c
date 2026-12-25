typedef enum { gate_closed = -1, gate_open = 1 } Gate;
struct Valve {
    Gate inlet;
    volatile Gate inlet;  //! error:19
};
