// N3096 6.8.6.4. A scalar cannot initialize the structure result.
struct Reading { int key; };
struct Reading wrong(int key) {
    return key; //! error:12
}
