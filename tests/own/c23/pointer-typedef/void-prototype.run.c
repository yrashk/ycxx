// N3220 6.7.7.2 and 6.7.7.4p14. The top-level pointer qualifier does not affect compatibility.
typedef void *Handle;
typedef void *const FixedHandle;
int inspect(Handle value);
int inspect(FixedHandle value);
int inspect(void *value);

int main(void) {
    return 0;
}
