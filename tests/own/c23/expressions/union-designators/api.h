union Narrow { int full; unsigned char byte; };
union Wide { unsigned char byte; int full; };
union Pair { int left; int other; };

int effect(int n);
int inspect_byte(union Narrow *p);
int inspect_full(union Wide *p);
int inspect_left(union Pair *p);
int inspect_other(union Pair *p);

int shrink(int n);
int extend(int n);
int switch_back(int n);
int switch_out(int n);
