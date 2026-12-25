typedef enum { first_idle, first_active } First;
typedef First FirstAlias;
typedef enum { other_idle, other_active } Other;
int combine(const First, unsigned int);
int combine(unsigned int, Other);
