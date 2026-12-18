// N3220 6.2.1p4,7 and 6.7.3.1p2. The first parameter hides the file-scope name.
typedef int Number;
typedef Number Index;
int combine(int Index, Index second); //! error
