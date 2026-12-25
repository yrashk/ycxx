// N3096 6.2.3 and 6.7p3. A function and typedef share the ordinary name space.
int Poll(void);
typedef int Poll(void); //! error:13
