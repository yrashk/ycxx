// N3096 6.7p3 and 6.7.8p3. A function and its pointer are distinct types.
typedef int Poll(void);
typedef int (*Poll)(void); //! error:15
