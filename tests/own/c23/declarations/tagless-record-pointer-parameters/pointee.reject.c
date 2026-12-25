// N3220 6.7.7.2 and 6.7.7.4p14. Top-level const cannot replace pointee const.
typedef struct { int shift; } Phase;
typedef Phase State;
int parse(const Phase *state);
int parse(State *const state); //! error:5
