// N3220 6.7.7.2 and 6.7.7.4p14. Nested pointed-to qualifiers remain significant.
typedef int (*View)(const int *);
typedef int (*Edit)(int *);
extern View choose(void);
extern Edit choose(void); //! error:13
