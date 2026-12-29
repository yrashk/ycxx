// N3096 6.2.7 and 6.7.6.3p14. Equal members do not identify distinct tags.
typedef struct Debit { int amount; } Charge;
struct Credit { int amount; };
typedef int (*Post)(Charge);
typedef int (*Post)(struct Credit); //! error:15
