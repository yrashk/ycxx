// [class.mem]. Different pointer qualifiers cannot distinguish two members of the same name.
typedef long Sequence;
struct Journal {
    const Sequence *volatile sample,
                   *const sample; //! error:27
};
