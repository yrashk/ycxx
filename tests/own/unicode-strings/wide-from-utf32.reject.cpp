// [dcl.init.string]: a UTF-32 string does not initialize a wchar_t array, nor a wide string a
// char32_t one, although both have 4-byte UTF-32 code units here (#1117).
wchar_t w[] = U"abc";   //! error
char32_t u[] = L"abc";  //! error
