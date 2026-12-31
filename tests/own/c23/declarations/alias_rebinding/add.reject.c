// N3096 6.7 and 6.7.3. A later qualifier changes the type of the same name.
typedef struct Sensor { int level; } Probe;
typedef Probe Reading;
typedef Reading Active;
typedef volatile Probe Active; //! error:24
