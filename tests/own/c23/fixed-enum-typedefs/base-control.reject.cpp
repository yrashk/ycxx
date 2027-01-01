// [dcl.enum] and [dcl.typedef].
enum Code : short;
typedef enum Code : int { Done } Result; //! error
