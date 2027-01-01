// N3096 6.2.7. The compatible integer precedes the second enum.
// FLAGS: -fcompat=clang -pedantic-errors
// XFAIL: gcc #5002 GCC keeps the enum in a mixed composite.
enum E : int { e0 };
enum F : int { f0 };

extern enum E item_eif;
extern int item_eif;
enum F item_eif;

extern enum E *link_eif;
extern int *link_eif;
enum F *link_eif;

extern enum F item_fie;
extern int item_fie;
enum E item_fie;

extern enum F *link_fie;
extern int *link_fie;
enum E *link_fie;

extern int item_ief;
extern enum E item_ief;
enum F item_ief;

extern int *link_ief;
extern enum E *link_ief;
enum F *link_ief;

extern int item_ife;
extern enum F item_ife;
enum E item_ife;

extern int *link_ife;
extern enum F *link_ife;
enum E *link_ife;
