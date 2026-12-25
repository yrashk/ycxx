typedef struct GroveSettings { int flags; } GroveSettings;
typedef GroveSettings Alias;
extern int acquire(GroveSettings);
extern int acquire(volatile Alias settings);
