// N3096 6.5.2.2 and 6.7.2.2. The fixed unsigned enum supplies a zero and a small value.
// EXIT: 0
enum State : unsigned int { Idle = 0, Busy = 7 };
typedef enum State Saved;
int state(Saved);
enum State : unsigned { Busy = 7, Idle = 0 };
int state(enum State value) { return value; }

int main(void)
{
    if (state(Idle) != 0) return 1;
    return state(Busy) != 7;
}
