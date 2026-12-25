// N3220 6.2.1p7 and 6.7.3.3p12,15. Equal values can have distinct declarations.
enum { Before = -1, First, Second };
static_assert(Before < First);
enum { Last = 1 };
static_assert(Last == Second);
static_assert(Second - First == Last);
