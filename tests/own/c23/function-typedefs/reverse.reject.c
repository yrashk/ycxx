// N3096 6.2.3 and 6.7p3. Reversing the declarations retains the conflict.
typedef int Poll(void);
int Poll(void); //! error:5
