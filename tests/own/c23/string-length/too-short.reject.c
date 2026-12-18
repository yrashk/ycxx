// N3220 6.7.11p3,15. Only the final terminator may be omitted.
int inspect(void) {
    char bytes[2] = "abc"; //! error
    return bytes[0];
}
