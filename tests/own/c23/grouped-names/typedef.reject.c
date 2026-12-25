// N3220 6.2.3p1 and 6.7.1p4. The same ordinary name cannot also denote a typedef.
int (status)(void);
typedef int status; //! error:13
