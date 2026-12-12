template<class T> concept Member = __is_same(T, int);

struct Owner {
  template<Member> struct State;

  struct Promise {
    template<class> friend class Owner::State; //! error
  };
};
