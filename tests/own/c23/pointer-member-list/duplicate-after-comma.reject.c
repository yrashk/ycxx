typedef long Sequence;

struct Journal {
    const Sequence *volatile sample,
                   *const sample;
};
//! error@5:27
