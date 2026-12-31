// N3220 6.2.7 and 6.7.3.3. Check both declaration orders for each selected compatible integer.
typedef enum { idle, active } State;
typedef enum { left = -1, center, right } Direction;
int start(State *);
int start(unsigned int *);
int finish(unsigned int *);
int finish(State *);
int turn(Direction *);
int turn(int *);
int reset(int *);
int reset(Direction *);
