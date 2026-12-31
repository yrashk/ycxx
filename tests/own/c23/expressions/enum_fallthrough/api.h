typedef enum { Fault = -1, Ready = 0 } Status;
typedef enum { Open = 3, Poll = 7 } Action;

Status check(int value, Action action);
void cleanup(int value);
int finish(int value);
int start(int value);
int drain(int value);
