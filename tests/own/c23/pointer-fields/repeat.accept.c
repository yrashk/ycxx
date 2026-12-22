// N3096 6.7.2.3p1,4-5,12-13. Completing the pointed-to type preserves the member types.
struct Cache { struct Page *first; struct Page *slots[4]; };
struct Page { int number; };
struct Cache { struct Page *first; struct Page *slots[4]; };
