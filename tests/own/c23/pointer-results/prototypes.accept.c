// N3096 §§6.7p4, 6.7.6.1, 6.7.6.3. Compatible results through both aliases.
typedef const char Letter;
typedef Letter *Text;

Text title(int);
Letter *title(int);
const char *title(int);

typedef const volatile void *View;
const volatile void *inspect(void);
View inspect(void);

extern char *buffer(int);
char *buffer(int);
