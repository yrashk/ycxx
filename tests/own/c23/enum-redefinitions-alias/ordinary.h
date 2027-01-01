enum State { Off = -1, On = 1 };
typedef enum State Saved;
int read_state(enum State);
typedef enum State Saved;
int read_state(Saved value) { return value; }

int main(void) { return read_state(Off) != -1; }
