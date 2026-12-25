// N3220 6.7.1p5 and 6.7.7.4p14. A GNU suffix cannot reconcile different return types.
int measure(int);
long measure(int) __attribute__((warn_unused_result)); //! error:6
