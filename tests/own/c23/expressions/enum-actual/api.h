typedef enum { Hold = 0, Resume = 3, Finish = 11 } Action;
typedef enum { Rejected = -29, Accepted = 17 } Decision;

void send(Action);
Decision decide(Action);
void dispatch(int);
int request(int);
