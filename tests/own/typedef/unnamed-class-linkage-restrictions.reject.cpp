// [dcl.typedef]: restrictions apply to the linkage class and to its member classes recursively.
struct Base {};
typedef struct : Base { int value; } WithBase;                       //! error
typedef struct { int value = 1; } WithInitializer;                   //! error
typedef struct { static int value; } WithStaticMember;               //! error
typedef struct { using Alias = int; } *Pointer, WithMemberAlias;      //! error
typedef struct { struct A { struct B { int value = 1; }; }; } Nested;  //! error
typedef struct { int bits : [] { return 1; }(); } WithLambda;          //! error
typedef struct { int method() { return 3; } } Attributed __attribute__((unused));  //! error

typedef struct { int value; } Duplicate;
typedef Duplicate Duplicate;
typedef struct { float value; } Duplicate;                          //! error

// [dcl.fct]: a function return type cannot define a class, including through a typedef.
typedef struct { int value; } (*Factory)();                          //! error
typedef struct { int value; } (*MixedFactory)(), Value;              //! error
struct Owner {
  typedef struct { int value; } (*MemberFactory)(), MemberValue;     //! error
};
