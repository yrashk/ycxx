// WG14 N3096 6.7.2.3p4; complete type is required for definitions, not these prototypes.
struct Reading;
typedef struct Reading InitialReading;
extern InitialReading collect(int selector);

struct Reading { int code; int count; };
typedef struct Reading FinalReading;
extern FinalReading collect(int input);
