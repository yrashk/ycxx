// [dcl.enum] and [dcl.typedef]. Each enum definition introduces a distinct type.
typedef enum { Off, On } Mode;
typedef enum { No, Yes } Mode; //! error:26
