// N3220 6.7.7.3. A four-GiB member fits the LP64 targets.
// Each individual factor of the separate overflow case also fits.
struct CapacityProduct {
  unsigned short cells[32768][65536];
  int trailer;
};
struct PeerMathFactors {
  unsigned long long cells[2147483647];
};
