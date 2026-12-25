// WG14 N3096 6.2.7 and 6.7.6.3 govern the underlying C declarations.
extern int read_measure(int key);
extern int read_measure(int key) __attribute__((warn_unused_result()));
extern int read_measure(int key);

int retain_measure(int key)
{
    return read_measure(key);
}
