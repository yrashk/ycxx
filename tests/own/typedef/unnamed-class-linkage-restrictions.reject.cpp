// [dcl.typedef]: restrictions apply to the linkage class and to its member classes recursively.
struct Base {};
typedef struct : Base { int value; } WithBase;                       //! error
typedef struct { int value = 1; } WithInitializer;                   //! error
typedef struct { static int value; } WithStaticMember;               //! error
typedef struct { using Alias = int; } *Pointer, WithMemberAlias;      //! error
typedef struct { struct A { struct B { int value = 1; }; }; } Nested;  //! error
typedef struct { int bits : [] { return 1; }(); } WithLambda;          //! error
