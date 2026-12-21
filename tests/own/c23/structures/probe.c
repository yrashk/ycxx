// WG14 N3096 6.10.1. The second branch probes the GCC extension in C.
int main(void) {
#if defined(__cplusplus)
    return 1;
#elif defined(__has_cpp_attribute)
    return 2;
#else
    return 3;
#endif
}
