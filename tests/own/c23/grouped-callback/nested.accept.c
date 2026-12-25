// N3096 6.2.1p4,7. Inner names may shadow outer names and expire at the nested ')'.
typedef long Count;
int record(int id, int (*visit)(int id, int Count), Count n);
int record(int, int (*)(int, int), long);
