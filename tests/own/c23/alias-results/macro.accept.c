// N3220 6.10.5 and 6.7.7.4p14. The replacement list supplies the visible alias.
typedef struct Session State;
#define RESULT State
extern RESULT *create(void *context);
struct Session *create(void *);
