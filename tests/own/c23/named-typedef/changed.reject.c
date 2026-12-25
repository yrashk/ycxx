// N3096 6.7.2.3p1 and N3220 6.7.3.4p1. A fresh alias does not allow changing the structure.
typedef struct Span { int length; } Range;
typedef struct Span { long length; } Extent; //! error:16
