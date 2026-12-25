// PEER: reader.cpp
// N3096 §6.2.2p5. File-scope const alone leaves external linkage.
const unsigned limit = 7u * 6u;
int check_limit(const unsigned *p);

int main(void) {
    return check_limit(&limit);
}
