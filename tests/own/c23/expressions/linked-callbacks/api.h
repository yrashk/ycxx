typedef int (*Hook)(int);
int initial(int);
int alternate(int);
extern Hook active;
extern Hook table[3];
extern Hook const locked;
extern Hook remote;

int direct(int n);
int indexed(int i, int n);
int fixed(int n);
int imported(int n);
int shadow(int n);
