int main(void) {
    Entry leaf = {3, nullptr, nullptr};
    Entry branch = {5, nullptr, &leaf};
    Entry trunk = {7, &branch, &leaf};
    Entry *root = &trunk;
    if (append(&root, &leaf) != 1 || root != &trunk) return 1;
    if (trunk.left != &branch || branch.left != &leaf || leaf.left) return 2;
    if (trunk.right != &leaf || branch.right != &leaf || leaf.right) return 3;
    if (!start(&branch) || !fresh(&trunk) || !member(&leaf)) return 4;
    if (!inspect(&trunk, &branch) || inspect(&trunk, &leaf)) return 5;
    return trunk.key != 7 || branch.key != 5 || leaf.key != 3;
}
