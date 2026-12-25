// GNU word mode and N3096 6.7p3. Signedness distinguishes the two types.
typedef unsigned long Count;
typedef int Count __attribute__((mode(word))); //! error:13
