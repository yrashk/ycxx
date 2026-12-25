// GNU spellings of restrict follow the same parameter adjustment as N3220 6.7.7.4p14.
int transfer(char *__restrict out, const char *__restrict__ in);
int transfer(char *, const char *);
