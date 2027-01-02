// N3096 6.7.6.2 and 6.7.6.3. Only the first parameter denotes a function.
int inspect(int (int), int (*)[3]);
int inspect(int (*cb)(int), int rows[][3]);
