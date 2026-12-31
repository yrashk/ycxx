// N3096 6.2.3 and 6.7.2.1. Member names share a name space in one record.
void build(void) {
    static struct {
        int code;
        const char *code; //! error:21
    } rows[] = {{7, "box"}};
}
