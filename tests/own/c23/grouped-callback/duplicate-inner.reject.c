// N3220 6.7.1p4. The two inner parameters occupy the same prototype scope.
int record(int (*visit)(int id, int id)); //! error:37
