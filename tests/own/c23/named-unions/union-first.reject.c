// N3220 6.7.3.4p1. The alias has already introduced a union tag.
typedef union State Snapshot;
struct State; //! error
