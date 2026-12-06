// [expr.prim.id.unqual]: a member expression and an lvalue reference are not move-eligible.
struct Result {
    Result(int);
    Result(const Result&) = delete;
    Result(Result&&);
};

struct Holder { Result member; };

auto from_member(Holder holder) {
    return holder.member; //! error
}

auto from_lvalue_reference(Result& parameter) {
    return parameter; //! error
}
