// N3220 6.7.3.2p3. A typedef for void itself still denotes an incomplete type.
typedef void Nothing;
struct State {
    Nothing user; //! error:13
};
