extern "C" {
#include "record.h"
int read_key(const Entry *, int);
int converted(const Entry *, int);
int high(const Symbol *, int);
int position(Entry *, int, Entry *);
int view(const Entry *, int, const Entry *);
}
#include "caller.h"
