// N3096 6.2.7 and 6.9.2. The first distinct enum conflicts at its declarator.
enum E : int { e0 };
enum F : int { f0 };
extern enum E item_efi;
extern enum F item_efi; //! error:15
int item_efi;
