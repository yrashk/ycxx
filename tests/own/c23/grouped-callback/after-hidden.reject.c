// N3096 6.2.1p4,7. The grouped name hides Count in the following outer parameter.
typedef long Count;
int record(int (*Count)(int), Count n); //! error:31
