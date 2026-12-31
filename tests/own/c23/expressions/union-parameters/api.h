union Token { int first; int second; };
typedef union Token Alias;

int update(union Token *item, int n);
int peek(const Alias *item);
int read_first(Alias item);
int read_second(union Token item);
int relay(Alias item);
int observe(union Token item);
