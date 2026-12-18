// N3220 6.2.3 and 6.7.1p4. Functions and typedef names share the ordinary name space.
typedef int Number;
typedef Number measure;
int measure(void); //! error
