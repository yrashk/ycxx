// N3096 6.7 and 6.7.3. A bare synonym carries the original const qualifier.
typedef struct Sensor Probe;
typedef const Probe Reading;
typedef Reading Active;
typedef Probe Active; //! error:15
