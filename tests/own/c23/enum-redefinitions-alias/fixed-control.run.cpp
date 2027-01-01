// [dcl.enum] and [dcl.typedef]. Repeat only the opaque declaration in C++.
// EXIT: 0
enum State : signed int { Off = -1, On = 1 };
typedef enum State Saved;
int read_state(Saved);
enum State : int;
typedef enum State Saved;
int read_state(enum State value) { return value; }

int main() { return read_state(Off) != -1; }
