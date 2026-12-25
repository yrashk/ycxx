// N3096 6.2.7 and 6.7.6.3. The array parameter adjusts before the types are compared.
typedef int (*Scan)(const int *, int);
struct Decoder { int (*scan)(const int data[4], int count); };
struct Decoder { Scan scan; };
