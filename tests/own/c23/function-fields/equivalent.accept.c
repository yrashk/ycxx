// N3220 6.7.7.2p1-2 and 6.7.9p3. The two member types denote the same pointer type.
typedef int Check(int);
typedef Check Verify;
typedef int (*Pointer)(int);
struct Hooks {
    Verify *first;
    Pointer second;
};
