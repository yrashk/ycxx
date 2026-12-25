// N3096 6.7.6.3. The attribute cannot reconcile different parameter types.
extern void *reserve_space(unsigned int);
extern void *reserve_space(unsigned long) __attribute__((__malloc__)); //! error:14
