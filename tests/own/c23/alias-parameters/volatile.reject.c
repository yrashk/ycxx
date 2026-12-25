// N3220 6.7.7.2p2 and 6.7.7.4p14. The derived pointer alias drops pointee volatile.
typedef struct Device Port;
typedef struct Device *Handle;
int inspect(volatile Port *);
int inspect(Handle); //! error:5
