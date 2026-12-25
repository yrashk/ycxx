// N3220 6.7.1p4 and 6.7.3.4p9. Equal values do not unify two tagless types.
typedef enum { Off, On } Mode;
typedef enum { No, Yes } Mode; //! error:26
