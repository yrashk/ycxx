struct MoveOnly { MoveOnly(const MoveOnly&) = delete; };

template<class T>
struct Bucket {
  Bucket(const Bucket& other) { T copy(*other.data); }  //! error
  T* data;
};

struct Database { Bucket<MoveOnly> bucket; };

Database duplicate(const Database& source) { return source; }
