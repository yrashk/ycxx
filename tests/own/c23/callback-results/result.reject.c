// N3220 6.7.7.4p14. Equal parameter lists cannot reconcile different callback results.
typedef int (*Poll)(void);
typedef long (*Sample)(void);
Poll (current)(int);
Sample (current)(int); //! error:9
