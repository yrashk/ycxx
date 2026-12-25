// N3096 6.7.2.1 and 6.7.8p3. A tagless record contains two distinct enum types.
typedef enum { Blocked = -2, Waiting, Ready, Active } Status;
typedef enum { Idle, Running = 4 } Mode;
typedef Status Reading;
typedef struct {
    char head;
    const Reading state;
    Mode mode;
    char tail;
} Indicator;
static_assert(Blocked == -2 && Active == 1 && Running == 4);
