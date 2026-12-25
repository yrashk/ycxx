typedef struct GroveSettings { int flags; } GroveSettings;
extern int acquire(void *state, const char *mode, GroveSettings settings);
