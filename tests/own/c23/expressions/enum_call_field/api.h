typedef enum { Failed = -29, Waiting = 0, Done = 41 } Outcome;
typedef Outcome Status;
struct Job { int key; Status status; int guard; };

Outcome compute(struct Job *);
Status compute(struct Job *);
void refresh(struct Job *);
int evaluate(struct Job *);
