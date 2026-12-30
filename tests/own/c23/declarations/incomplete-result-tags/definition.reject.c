// N3096 6.9.1p3. The definition requires a complete result even without a return.
struct Event;
struct Event next_event(int);
struct Event next_event(int index) { for (;;) {} } //! error:14
struct Event { int id; };
