// GNU word mode and N3096 6.7.6.3p14. Both signatures must agree.
typedef int Distance __attribute__((mode(word)));
typedef unsigned int Index __attribute__((__mode__(__word__)));
typedef Index Offset;
Distance seek(Offset position);
long seek(unsigned long);
