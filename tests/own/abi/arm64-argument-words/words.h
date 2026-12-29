struct Pair {
    long long first;
    long long second;
};

#define WORD_PARAMS                                                                 \
    int a1, int a2, int a3, int a4, int a5, int a6, int a7, int a8,                 \
    int a9, int a10, int a11, int a12, int a13, int a14, int a15, int a16,          \
    int a17, int a18, int a19, int a20, int a21, int a22, int a23,                  \
    int a24, int a25, int a26, int a27, int a28, int a29, int a30,                  \
    Pair pair, short tail

#define WORD_ARGS                                                                   \
    1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16,                          \
    17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30,                         \
    Pair{0x123456789abcdefLL, -0x76543210fedcbaLL}, -12345

#define WORDS_MATCH                                                                 \
    (a1 == 1 && a2 == 2 && a3 == 3 && a4 == 4 && a5 == 5 && a6 == 6 &&              \
     a7 == 7 && a8 == 8 && a9 == 9 && a10 == 10 && a11 == 11 && a12 == 12 &&        \
     a13 == 13 && a14 == 14 && a15 == 15 && a16 == 16 && a17 == 17 &&               \
     a18 == 18 && a19 == 19 && a20 == 20 && a21 == 21 && a22 == 22 &&               \
     a23 == 23 && a24 == 24 && a25 == 25 && a26 == 26 && a27 == 27 &&               \
     a28 == 28 && a29 == 29 && a30 == 30 && pair.first == 0x123456789abcdefLL &&    \
     pair.second == -0x76543210fedcbaLL && tail == -12345)

using Receiver = bool (*)(WORD_PARAMS);
bool peer_receive(WORD_PARAMS);
bool main_receive(WORD_PARAMS);
bool peer_direct();
bool peer_indirect(Receiver receive);
bool main_indirect(Receiver receive);
bool peer_send_pointer();
