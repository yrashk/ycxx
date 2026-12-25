// N3096 6.7p3. The second declaration moves const to the pointee.
typedef int *const Anchor;
typedef const int Item, *Anchor; //! error:26
