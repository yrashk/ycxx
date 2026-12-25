// N3096 6.7p4. Two distinct pointer result types remain incompatible.
extern char *reserve_text(int) __attribute__((malloc));
extern int *reserve_text(int); //! error:13
