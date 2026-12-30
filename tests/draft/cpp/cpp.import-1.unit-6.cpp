export module f;
export import "./cpp.import-1.a.h";

int a = Y;      // OK
// PP-EXPECT: export module f;
// PP-EXPECT: export import "./cpp.import-1.a.h";
// PP-EXPECT: int a = 45;
