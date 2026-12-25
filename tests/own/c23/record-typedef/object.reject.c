// N3096 6.2.3 and 6.7. The object and typedef share an ordinary name space.
int Reading;
typedef struct { short level; } Reading; //! error
