// N3096 6.2.7 and 6.7.6.3. The alias names a fixed unsigned enum, incompatible with int.
enum State : unsigned int { Idle = 0, Busy = 7 };
typedef enum State Saved;
int state(Saved);
int state(int value) { return value; }
//! error@5:5
