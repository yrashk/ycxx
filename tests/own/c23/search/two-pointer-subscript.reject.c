// N3220 6.5.3.2p1.
int read_at(const int *p, const int *q) {
    return p[q]; //! error
}
