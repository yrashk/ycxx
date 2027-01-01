// [dcl.enum] and [dcl.typedef]. The alias still denotes the same enumeration after a redeclaration.
// EXIT: 0
enum State : int { Off = -1, On = 1 };
typedef State Saved;
int read_state(Saved);
enum State : int;
int read_state(State state) { return state; }

int main() { return read_state(On) != 1; }
