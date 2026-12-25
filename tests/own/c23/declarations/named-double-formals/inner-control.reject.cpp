// [dcl.link]. C linkage precludes an overload with a different inner pointer type.
typedef struct Node Item;
extern "C" int take(Item *const *slot);
extern "C" int take(struct Node **const slot); //! error
