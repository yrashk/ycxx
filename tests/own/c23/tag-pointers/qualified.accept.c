// N3220 6.7.7.2p1-2 and 6.7.7.4p14. Pointer qualification does not change the parameter type.
struct Port;
typedef volatile struct Port *const Fixed;
typedef volatile struct Port *Movable;
int read_port(Fixed);
int read_port(Movable);
