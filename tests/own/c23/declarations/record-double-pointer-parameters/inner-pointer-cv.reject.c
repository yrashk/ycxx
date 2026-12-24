typedef struct { int amount; } ValveSample;

extern int open_valve(ValveSample *const *slot);
extern int open_valve(ValveSample **slot); //! error:12
