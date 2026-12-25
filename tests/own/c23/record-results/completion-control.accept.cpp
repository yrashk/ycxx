// [dcl.fct] and [dcl.typedef]. A declaration may return the still incomplete class.
struct Reading;
typedef struct Reading InitialReading;
extern InitialReading collect(int selector);
struct Reading { int code; int count; };
typedef struct Reading FinalReading;
extern FinalReading collect(int input);
