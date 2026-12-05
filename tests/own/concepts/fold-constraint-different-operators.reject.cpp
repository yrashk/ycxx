// [temp.constr.order]: folds with different operators cannot subsume one another.
template<class T> concept Small = sizeof(T) >= 2;
template<class T> concept Wide = Small<T> && sizeof(T) >= 4;

template<class... Ts> requires (Small<Ts> || ...)
constexpr int select(Ts...) { return 1; }
template<class... Ts> requires (... && Wide<Ts>)
constexpr int select(Ts...) { return 2; }

static_assert(select(1, char(2)) == 1);
constexpr int ambiguous = select(1, 2); //! error
