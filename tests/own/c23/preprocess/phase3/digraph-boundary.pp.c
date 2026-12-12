// PP-EXPECT: int c23_digraphs <: :> = { 9 }; int c23_glued(void) <% return 9; %>

%:define C23_PASTE(left, right) left %:%: right

int c23_digraphs C23_PASTE(<::, >) = { 9 };
int C23_PASTE(c23_, glued)(void) <% return 9; %>
