// N3096 6.7.2.3p4. A synonym formed before the repeat names the same parameter type afterward.
// EXIT: 0
enum State { Off = -1, On = 1 };
typedef enum State Saved;
int read_state(Saved);
enum State { On = 1, Off = -1 };
int read_state(enum State state) { return state; }

int main(void) { return read_state(On) != 1; }
