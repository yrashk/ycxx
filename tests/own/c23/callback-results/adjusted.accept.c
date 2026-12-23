// N3220 6.7.7.4p6,14. The two callback signatures agree after array adjustment.
typedef int (*Scan)(const int data[4], int count);
typedef int (*Reader)(const int *, int);
Scan current(void);
Reader current(void);
