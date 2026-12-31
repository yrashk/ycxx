// N3096 6.2.7 and 6.7.6.3. The declarations disagree on the function result type.
typedef enum { Busy = -7, Free = 19 } State;
State poll_state(int);
int *poll_state(int); //! error:6
