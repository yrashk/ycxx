// N3220 6.7.3.4p4-5 and 6.7.7.4p14. Completing the tag leaves the parameter type unchanged.
struct Device;
typedef struct Device *Handle;
int reset(Handle);
struct Device { int number; };
int reset(struct Device *target);
