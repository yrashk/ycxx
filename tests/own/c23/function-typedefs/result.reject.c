// N3096 6.7p3 and 6.7.6.3. The result types differ.
typedef int Poll(void);
typedef long Poll(void); //! error:14
