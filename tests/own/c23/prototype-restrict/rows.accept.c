// N3220 6.7.4.1p2 and 6.7.7.4p14. The pointer to the complete row loses outer restrict.
int sum_row(const int (*restrict row)[4]);
int sum_row(const int (*)[4]);
int clear_row(int (*restrict)[3]);
int clear_row(int (*row)[3]);
