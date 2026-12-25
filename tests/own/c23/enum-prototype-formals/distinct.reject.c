// N3220 6.7.1p5 and 6.7.3.4p9. Matching values do not merge two tagless enums.
typedef enum { Idle, Running } State;
typedef enum { Closed, Open } Gate;
int inspect(State);
int inspect(Gate); //! error:5
