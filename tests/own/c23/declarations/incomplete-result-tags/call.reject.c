// N3096 6.5.2.2p1. A discarded call still requires the complete result type.
struct Event;
struct Event next_event(int);
void discard(void) {
    next_event(3); //! error:5
}
struct Event { int id; };
