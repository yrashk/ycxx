// N3220 6.7.3.3 and 6.7.7.2. This enum is compatible with int on the tested targets.
typedef enum { low = -1, high = 1 } Limit;
int bound(Limit *);
int bound(unsigned int *); //! error:5
