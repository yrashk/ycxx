// N3096 6.2.7 and 6.7.6.3. A pointer result conflicts with the enum result.
typedef enum { Off = -1, On = 1 } Power;
Power read_power(int);
int *read_power(int); //! error:6
