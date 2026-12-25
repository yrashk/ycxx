// The ordinary function identifier cannot acquire an incompatible return type.
typedef struct { int code; int count; } Outcome;
extern int examine(void);
extern Outcome examine(void); //! error
