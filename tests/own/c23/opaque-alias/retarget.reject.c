// N3220 6.7.1p4 and 6.7.3.4p9. A different incomplete tag changes the alias target.
typedef struct Socket Endpoint;
typedef struct Pipe Endpoint; //! error:21
