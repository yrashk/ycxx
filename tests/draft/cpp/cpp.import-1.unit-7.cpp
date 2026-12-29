import f;
int x = Y;      // error after preprocessing: Y is neither a defined macro nor a declared name
// PP-EXPECT: import f;
// PP-EXPECT: int x = Y;
