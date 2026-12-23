// N3096 6.7p3 and 6.7.2.2p12. The compatible integer and the enum remain distinct types.
typedef enum { Error = -1, Ok } Status;
typedef int Status; //! error:13
