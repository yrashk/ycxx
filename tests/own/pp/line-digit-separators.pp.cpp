// [cpp.line]/3-5 and [lex.icon].
// PP-EXPECT: int named_line = 481;
// PP-EXPECT: const char *name = "cxx-line-origin.cpp";
// PP-EXPECT: int next_line = 103;

#define WHERE 4'81 "cxx-line-origin.cpp"
#line WHERE
int named_line = __LINE__;
const char *name = __FILE__;
#line 1'03
int next_line = __LINE__;
