typedef int Register __attribute__ ((__mode__ (__word__)));
typedef signed int Signed __attribute__((mode(word)));
typedef unsigned int Unsigned __attribute__((__mode__(word)));
typedef long Register;
typedef long Signed;
typedef unsigned long Unsigned;
// GNU mode on LP64 targets. N3096 6.7p3 requires compatible typedef repeats.
typedef unsigned int Count __attribute__((mode(__word__)));
typedef unsigned long Count;
