// N3220 4p6 and 6.7.7.4p14. The GNU suffix does not change C function type compatibility.
int sample(int);
int sample(int index) __attribute__((__nothrow__));
int sample(int);
