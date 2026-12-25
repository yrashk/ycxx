// N3096 6.2.7 and 6.7.2.2p12. Native targets use unsigned int for this nonnegative range.
typedef enum { Read, Write } Access;
typedef Access Action;
int open_file(unsigned int);
int open_file(Action action);
int open_file(Access);
