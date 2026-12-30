// N3096 6.2.7 and 6.8.6.4. Matching lanes do not make unrelated tags compatible.
struct First { int lane[2]; };
struct Second { int lane[2]; };
struct First wrong(struct Second value) {
    return value; //! error:12
}
