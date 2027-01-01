union Sample { unsigned char byte; const int full; };
int inspect(union Sample *p);
int select_full(int n);
