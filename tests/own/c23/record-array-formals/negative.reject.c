// N3220 6.7.7.3. A computed negative bound also violates the constraint.
struct Mark { int offset; };
int place(struct Mark marks[2 - 3]); //! error
