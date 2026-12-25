// PP-EXPECT: int result = 73; const char escape[] = "\n"; int next_line = 10;

#define re\
sult_value 73
int result = result_value;
const char escape[] = "\\
n";
/\
* int consumed; */
int next_line = __LINE__;
