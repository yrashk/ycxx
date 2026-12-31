struct Entry { int key; int value; };
extern struct Entry *external;
int store_value(int n);
int store_key(int n);
int retained(void);
