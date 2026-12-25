// [basic.def.odr]. Giving the second definition another alias still defines Span twice.
typedef struct Span { int length; } Range;
typedef struct Span { int length; } Extent; //! error:16
