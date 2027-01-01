// [dcl.enum] and [dcl.typedef].
typedef enum q : short { s } R;
typedef enum q R;
static_assert(sizeof(R) == sizeof(short));
