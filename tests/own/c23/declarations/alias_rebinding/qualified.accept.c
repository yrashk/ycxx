// N3096 6.7, 6.7.3 and 6.7.8. Adding volatile preserves inherited const.
typedef struct Sensor Base;
typedef const Base Reading;
typedef Reading Sample;
typedef volatile Sample Live;
typedef const volatile Base Live;
struct Sensor { int level; };
typedef Live Latest;
typedef volatile Reading Latest;
