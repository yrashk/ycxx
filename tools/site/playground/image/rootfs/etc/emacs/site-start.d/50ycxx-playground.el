;;; 50ycxx-playground.el --- C and C++ modes in the ycxx playground image (#1990)
;; Debian's site-start loads this file for every Emacs. c-mode for .c and .h, c++-mode for
;; .cpp, .hpp and the C++ module units .cppm and .ixx, and highlighting in every buffer.
(add-to-list 'auto-mode-alist '("\\.[ch]\\'" . c-mode))
(add-to-list 'auto-mode-alist '("\\.\\(cpp\\|hpp\\|cppm\\|ixx\\)\\'" . c++-mode))
(global-font-lock-mode 1)
;; No native compilation in the background: the guest's CPU is emulated, and compiling cc-mode
;; and its friends with libgccjit when a C++ file is first opened would take minutes. The
;; byte-compiled code runs as it is.
(setq native-comp-jit-compilation nil)
