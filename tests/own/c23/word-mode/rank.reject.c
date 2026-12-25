// GNU word mode and N3096 6.7p3. Equal widths do not make distinct ranks compatible.
typedef int Distance __attribute__((mode(word)));
typedef long long Distance; //! error:19
