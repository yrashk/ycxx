// N3220 6.5.3.3p1. Even a discarded call requires the result type to be complete.
typedef struct Event Entry;
Entry next_event(void);
void discard(void) {
    next_event(); //! error
}
