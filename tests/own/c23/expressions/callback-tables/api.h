typedef int (*Hook)(int);
int imported(int);
int alternate(int);
extern Hook hooks[8];
extern Hook vacant[3];
extern Hook unused[2];
extern Hook const fixed[2];
