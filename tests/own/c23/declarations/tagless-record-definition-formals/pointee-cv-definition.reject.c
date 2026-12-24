// N3096 6.7.6.1p2 and 6.7.6.3p14.
typedef struct { int revision; } SampleEntry;
typedef SampleEntry SameEntry;

int missing_entry(SampleEntry *pending);
int missing_entry(const SameEntry *const pending)  //! error@+0:5
{
    return pending == nullptr;
}
