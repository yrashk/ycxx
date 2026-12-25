// N3096 6.2.1p4,7. The grouped name enters scope after its entire declarator.
typedef long Count;
int record(int (*Count)(Count n));
int record(int (*visit)(long));
int reset(Count n);
