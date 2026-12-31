// N3220 6.2.7 and 6.7.7.4. Clang retains the compatible integer pointer.
// FLAGS: -fcompat=clang -pedantic-errors
// XFAIL: gcc #4852 GCC preserves the enum pointer and diagnoses the second distinct enum.
typedef enum { slow, fast } Speed;
typedef enum { busy, free_slot } State;
typedef enum { down = -1, up = 1 } Step;
typedef enum { cold = -2, hot = 2 } Band;

int start(unsigned int *);
int start(Speed *);
int start(State *);

int reset(unsigned int *);
int reset(State *);
int reset(Speed *);

int drive(Speed *);
int drive(unsigned int *);
int drive(State *);

int stop(State *);
int stop(unsigned int *);
int stop(Speed *);

int set(int *);
int set(Step *);
int set(Band *);

int get(int *);
int get(Band *);
int get(Step *);

int next(Step *);
int next(int *);
int next(Band *);

int prior(Band *);
int prior(int *);
int prior(Step *);
