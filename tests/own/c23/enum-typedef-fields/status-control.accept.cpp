// [dcl.enum] and [class.mem]. Distinct enum types occupy adjacent native int-sized fields.
typedef enum { Blocked = -2, Waiting, Ready, Active } Status;
typedef enum { Idle, Running = 4 } Mode;
typedef Status Reading;
typedef struct {
    char head;
    const Reading state;
    Mode mode;
    char tail;
} Indicator;
static_assert(sizeof(Indicator) == 16 && alignof(Indicator) == 4);
static_assert(__builtin_offsetof(Indicator, state) == 4);
static_assert(__builtin_offsetof(Indicator, mode) == 8);
static_assert(__builtin_offsetof(Indicator, tail) == 12);
