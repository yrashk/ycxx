// N3096 6.2.1p4,7. The first inner parameter hides Count within the callback.
typedef long Count;
int record(int (*visit)(int Count, Count n)); //! error:36
