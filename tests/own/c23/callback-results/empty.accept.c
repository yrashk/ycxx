// N3220 6.7.7.2 and 6.7.7.4. The outer function returns a pointer, the callback returns void.
typedef void (*Notify)(void);
extern Notify listener(void);
