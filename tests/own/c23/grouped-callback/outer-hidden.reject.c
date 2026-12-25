// N3096 6.2.1p4,7. The earlier outer parameter hides Count inside the callback.
typedef long Count;
int record(int Count, int (*visit)(Count n)); //! error:36
