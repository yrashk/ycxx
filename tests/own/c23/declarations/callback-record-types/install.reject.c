// N3096 6.2.7 and 6.7.6.3p14. The callback parameter changes nominal type.
typedef struct Debit { int amount; } Charge;
struct Credit { int amount; };
typedef int (*Visit)(Charge);
typedef int (*Visitor)(struct Credit);
extern int install(Visit);
extern int install(Visitor); //! error:12
