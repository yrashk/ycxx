// N3096 6.7.6.3 and 6.7.8p3. These aliases denote function types.
typedef long Transfer(void *context, char *buffer, unsigned long length);
typedef long Publish(void *, const char *, unsigned long);
typedef int Move(void *context, long *offset, int origin);
typedef int Close(void *);
typedef void Notify(void);
typedef const char *Describe(int);
