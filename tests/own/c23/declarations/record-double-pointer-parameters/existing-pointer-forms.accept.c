typedef struct { int marker; } SlotAttribute;
typedef SlotAttribute *AttributePointer;

extern int inspect_one(const SlotAttribute *);
extern int inspect_prederived(AttributePointer *);
extern int inspect_builtin(int **);
