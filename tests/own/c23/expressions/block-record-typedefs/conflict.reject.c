// N3096 6.7.8. The same typedef name cannot bind two distinct structure types here.
int conflict(void)
{
    struct First { int key; };
    struct Second { int key; };
    typedef struct First Alias;
    typedef struct Second Alias;
    return 0;
}
//! error@7:27
