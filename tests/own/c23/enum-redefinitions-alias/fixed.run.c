// N3096 6.7.2.3 and 6.7.8. The alias names the same fixed enum across the two definitions.
// EXIT: 0
enum State : signed int { Off = -1, On = 1 };
typedef enum State Saved;
int read_state(Saved);
enum State : int { On = 1, Off = -1 };
typedef enum State Saved;
int read_state(enum State value) { return value; }

int main(void) { return read_state(Off) != -1; }
