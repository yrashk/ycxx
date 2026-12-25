// PP-EXPECT: [[c23::direct]] int c23_direct; [[c23::pasted]] int c23_pasted;

#define C23_PASTE(left, right) left ## right

[[c23::direct]] int c23_direct;
[[c23 C23_PASTE(:, :) pasted]] int c23_pasted;
