// N3220 6.7.1p4 and 6.7.7.4p14. The return types differ.
typedef int (*Poll)(void);
typedef long (*Poll)(void); //! error:16
