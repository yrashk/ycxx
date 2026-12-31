// N3220 6.7.4.1 and 6.7.7.4. Only pointer-object qualification adjusts away.
typedef enum { off, on } State;
typedef const State Input;
int sample(Input *out);
int sample(State *const out); //! error:5
