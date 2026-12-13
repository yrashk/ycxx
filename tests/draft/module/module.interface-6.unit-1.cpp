export module M;
int g;
export namespace N {
  int x;                        // OK
  using ::g;                    //! error: ::g has module linkage
}
