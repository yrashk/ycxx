typedef struct GroveSettings GroveSettings;
extern int acquire(GroveSettings);
struct GroveSettings { int flags; };
extern int acquire(const GroveSettings settings);
