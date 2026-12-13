// #3718: an unsatisfied requires-clause or a copy-initialization the explicit-specifier forbids
// leaves a deduction-guide out ([over.match.class.deduct]/1, [over.match.copy]/1.1).
template <class T> struct identity { using type = T; };
template <class W> struct View {
  View(typename identity<W>::type) {}
};
template <class W>
  requires(sizeof(W) == 4)
View(W) -> View<W>;
template <class T> struct Box {
  Box(typename identity<T>::type) {}
};
template <class T> explicit(sizeof(T) == 1) Box(T) -> Box<T>;

View a(1);
View b('c'); //! error
Box c = 1;
Box d = 'c'; //! error
