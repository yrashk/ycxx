// N3096 6.7.2.2p6-7, 6.7.2.3 and 6.7.8.
typedef enum q : short { s } R;
typedef enum q R;
static_assert(sizeof(R) == sizeof(short));
