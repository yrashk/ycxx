// PP-EXPECT: const char c23_raw[] = "prefix" "(raw)"; const char c23_u8raw[] = "utf" "(raw)"; const char c23_string[] = "tagged"; int c23_character = 'z'; const unsigned char c23_u8string[] = u8"tagged";

#define R "prefix"
#define u8R "utf"
#define c23_suffix ;

const char c23_raw[] = R"(raw)";
const char c23_u8raw[] = u8R"(raw)";
const char c23_string[] = "tagged"c23_suffix
int c23_character = 'z'c23_suffix
const unsigned char c23_u8string[] = u8"tagged"c23_suffix
