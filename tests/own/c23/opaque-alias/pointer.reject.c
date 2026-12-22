// N3220 6.7.7.2p2. The second pointer refers to a different incomplete type.
typedef struct Input Source;
typedef struct Output Sink;
typedef Source *Port;
typedef Sink *Port; //! error:15
