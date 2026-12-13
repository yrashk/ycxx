// [cpp.predefined] specifies the value for char8_t and the UTF-8 array initialization rules.
#if __cpp_char8_t != 202207L
#error unexpected char8_t feature-test macro
#endif
__cpp_char8_t
// PP-EXPECT: 202207L
