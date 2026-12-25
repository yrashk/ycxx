// N3220 6.7.7.2 and 6.7.7.3. The computed bound counts pointer elements.
struct Pool {
    void *slots[(17 - 2) / 3];
    int count;
};
