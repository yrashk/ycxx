// N3096 6.2.7. The two declarations disagree on the pointee type.
long *p;
extern long long *p; //! error
