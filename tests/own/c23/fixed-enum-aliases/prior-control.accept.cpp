// [dcl.enum] and [dcl.typedef].
enum q : short { s };
typedef enum q T;
static_assert(sizeof(T) == sizeof(short));
