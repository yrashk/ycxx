union Count { int value; unsigned int alternate; };
union Byte { unsigned char code; int storage; };
int inspect_count(union Count *p);
int inspect_byte(union Byte *p);
int cleared(void);
int positional(int n);
int designated(int n);
int converted(int n);
