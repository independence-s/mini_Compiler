#ifndef MINIC_COMPAT_STDIO_H
#define MINIC_COMPAT_STDIO_H

/*
 * Minimal stdio.h bundled with MiniC.
 *
 * MiniC only uses Clang to preprocess source files; it never compiles with a
 * native C compiler.  This header therefore contains just the declarations
 * needed by examples that use <stdio.h>, and it deliberately does not pull in
 * any host C library headers.
 */

int puts(const char *);

#endif /* MINIC_COMPAT_STDIO_H */
