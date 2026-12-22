// N3220 6.7.1p4 and 6.7.7.4p14. The parameter count changes.
typedef void (*Notify)(void);
typedef void (*Notify)(int); //! error:16
