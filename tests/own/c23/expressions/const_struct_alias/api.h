struct Gauge;
typedef const struct Gauge Reading;
typedef Reading Snapshot;

const struct Gauge *forward(Snapshot *source);
struct Gauge { int level; };
void publish(Reading **slot, Snapshot *next);
