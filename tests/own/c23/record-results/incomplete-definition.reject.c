// N3220 6.9.2p3. At the definition the return type must be complete.
typedef struct Event Entry;
Entry next_event(void) { for (;;) {} } //! error
