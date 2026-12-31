/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * VINE EDITOR                                                                     *
 *                                                                                 *
 * VINE is an extension of Kilo (think of the VI/VIM dynamic) with many            *
 * new features and shortcuts and even a configuration system.                     *
 *                                                                                 *
 * Thank you Salvatore Sanfilippo (antirez on github.com) for                      *
 * making the original "Kilo" editor.                                              *
 * ------------------------------------------------------------------------------- *
 *                                                                                 *
 * Copyright (c) 2026, Elis Stääf <salmonpest at gmail dot com>                    *
 * Copyright (c) 2016, Salvatore Sanfilippo <antirez at gmail dot com>             *
 *                                                                                 *
 * All rights reserved.                                                            *
 *                                                                                 *
 * Redistribution and use in source and binary forms, with or without              *
 * modification, are permitted provided that the following conditions are met:     *
 *                                                                                 *
 *  * Redistributions of source code must retain the above copyright notice,       *
 *    this list of conditions and the following disclaimer.                        *
 *                                                                                 *
 *  * Redistributions in binary form must reproduce the above copyright notice,    *
 *    this list of conditions and the following disclaimer in the documentation    *
 *    and/or other materials provided with the distribution.                       *
 *                                                                                 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND *
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED   *
 * WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE          *
 * DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE LIABLE FOR *
 * ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES  *
 * (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;    *
 * LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON  *
 * ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT         *
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS   *
 * SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.                    *
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

#define _DEFAULT_SOURCE
#define _BSD_SOURCE
#define _GNU_SOURCE

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/types.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#include <pwd.h>
#include <math.h>

#define VINE_VERSION "1.2"

#define VINE_HELP_FILE strcat(getpwuid(getuid())->pw_dir, "/.local/share/vine/help.txt")
#define VINE_CONF_FILE strcat(getpwuid(getuid())->pw_dir, "/.vinerc")

/* This mimics the Ctrl key by switching the
 * 3 upper bits of the key pressed to 0 */
#define CTRL_KEY(k) ((k) & 0x1f)

/* This is also some bit-magic */
enum {
    META_MASK = 0x80u
};
#define META_KEY(c) (META_MASK | (unsigned char)(c))

enum editorKey {
    BACKSPACE  = 127,
    ARROW_LEFT = 1000,
    ARROW_RIGHT,
    ARROW_UP,
    ARROW_DOWN,
    HOME_KEY,
    END_KEY,
    PAGE_UP,
    PAGE_DOWN
};

enum editorHighlight {
    HL_NORMAL = 0,
    HL_COMMENT,
    HL_MLCOMMENT,
    HL_KEYWORD1,
    HL_KEYWORD2,
    HL_STRING,
    HL_NUMBER,
    HL_MATCH,
    HL_TODO
};

#define HL_HIGHLIGHT_NUMBERS (1<<0)
#define HL_HIGHLIGHT_STRINGS (1<<1)

/* ==================== Data ==================== */

struct editorSyntax {
    char *filetype;
    char **filematch;
    char **keywords;
    char *singleline_comment_start;
    char *multiline_comment_start;
    char *multiline_comment_end;
    int  flags;
};

struct editorTheme {
    int hl_com;
    int hl_kw1;
    int hl_kw2;
    int hl_str;
    int hl_num;
    int hl_find;
    int hl_nil;
    int hl_lnum;
    int hl_statbar;
    int hl_bg;
};

typedef struct erow {
    int           idx;
    int           size;
    int           rsize;
    char          *chars;
    char          *render;
    unsigned char *hl;
    int           hl_open_comment;
} erow;

struct editorConfig {
    int    cx, cy;
    int    rx;
    int    rowoff;
    int    coloff;
    int    screenrows;
    int    screencols;
    int    numrows;
    erow   *row;
    int    dirty;
    char   *filename;
    char   statusmsg[80];
    time_t statusmsg_time;
    struct editorSyntax *syntax;
    struct termios orig_termios;
    int    tab_stop;
    int    linenum_padding;
};

struct editorConfig E;

void initEditor(); // <--- Configures "E"

// TODO: There is probably a cleaner way to structure this
// entire colorscheme mechanic
#define BLACK 30
#define RED 31
#define GREEN 32
#define YELLOW 33
#define BLUE 34
#define PURPLE 35
#define CYAN 36
#define WHITE 37
#define GREY 90
#define BRIGHT_RED 91
#define BRIGHT_GREEN 92
#define BRIGHT_YELLOW 93
#define BRIGHT_BLUE 94
#define BRIGHT_PURPLE 95
#define BRIGHT_CYAN 96

#define BG_BLACK 40
#define BG_RED 41
#define BG_GREEN 42
#define BG_YELLOW 43
#define BG_BLUE 44
#define BG_PURPLE 45
#define BG_CYAN 46
#define BG_WHITE 47
#define BG_GREY 100
#define BG_BRIGHT_RED 101
#define BG_BRIGHT_GREEN 102
#define BG_BRIGHT_YELLOW 103
#define BG_BRIGHT_BLUE 104
#define BG_BRIGHT_PURPLE 105
#define BG_BRIGHT_CYAN 106
#define BG_BRIGHT_WHITE 107
#define BG_DEFAULT 49

const struct editorTheme kilo_theme = {
    CYAN, YELLOW, GREEN, PURPLE,
    RED, BLUE, WHITE,

    GREY, WHITE, BG_DEFAULT
};

const struct editorTheme slate_theme = {
    GREY, GREEN, BLUE, YELLOW,
    YELLOW, CYAN, WHITE,

    WHITE, WHITE, BG_DEFAULT
};

const struct editorTheme evening_theme = {
    BRIGHT_BLUE, BRIGHT_GREEN, BRIGHT_YELLOW, BRIGHT_RED,
    BRIGHT_RED, BLUE, WHITE,

    YELLOW, WHITE, BG_DEFAULT
};

const struct editorTheme elflord_theme = {
    BRIGHT_BLUE, WHITE, BRIGHT_GREEN, BRIGHT_PURPLE,
    PURPLE, BLUE, CYAN,

    YELLOW, WHITE, BG_BLACK
};

const struct editorTheme murphy_theme = {
    RED, YELLOW, GREY, WHITE,
    WHITE, BLUE, BRIGHT_GREEN,

    YELLOW, WHITE, BG_BLACK
};

const struct editorTheme sonokai_theme = {
    GREY, RED, GREEN, BRIGHT_GREEN,
    PURPLE, BLUE, WHITE,

    GREY, WHITE, BG_DEFAULT
};

const struct editorTheme default_theme = {
    BRIGHT_BLUE, BRIGHT_CYAN, GREEN, BRIGHT_YELLOW,
    BRIGHT_RED, BLUE, WHITE,

    GREY, WHITE, BG_DEFAULT
};

const struct editorTheme light_theme = {
    CYAN, BLUE, RED, GREEN,
    GREEN, YELLOW, BLACK,

    BLACK, BLACK, BG_WHITE
};

const struct editorTheme quiet_theme = {
    GREY, WHITE, WHITE, WHITE,
    WHITE, WHITE, WHITE,
    
    GREY, WHITE, BG_BLACK
};

struct editorTheme T;

#define setTheme(theme) T = theme;

/* ==================== Syntax Highlighting ====================
 *
 * In order to add a new syntax, define two arrays with a list of file name
 * matches and keywords. The file name matches are used in order to match
 * a given syntax with a given file name: if a match pattern starts with a
 * dot, it is matched as the last past of the filename, for example ".c".
 * Otherwise the pattern is just searched inside the filename, like "Makefile".
 *
 * The list of keywords to highlight is just a list of words, however if
 * there's a trailing '|' character added at the end, they are highlighted in
 * a different color, so that you can have two different sets of keywords.
 *
 * Finally add a stanza in the HLDB global variable with two arrays
 * of strings, and a set of flags in order to enable highlighting of
 * comments and numbers.
 *
 * The characters for single and multi line comments must be exactly two
 * and must be provided as well (see the C language for example).
 *
 * The default syntax highlighted languages are: C, Python, Go, Rust and
 * Shellscript.
 */

char *C_HL_extensions[] = { ".c", ".h", ".cpp", ".hpp",
                            ".cc", ".hh", ".cxx", ".hxx", NULL };
char *C_HL_keywords[] = {
    "break", "case", "continue", "default", "do", "else",  "for", "goto", "if", "return",
    "sizeof", "switch",  "while", "__asm__", "NULL", "alignas", "alignof", "and", "and_eq", "asm",
    "bitand", "bitor", "compl", "const_cast", "delete", "dynamic_cast", "export", "false", "struct",
    "friend", "using", "new", "noexcept", "not", "not_eq", "nullptr", "operator", "or", "or_eq",
    "reinterpret_cast", "static_assert", "static_cast", "this", "throw", "true", "try", "typeid", 
    "xor", "xor_eq", "#define", "#include", "#if", "#ifdef", "#ifndef", "#endif", "#error",
    "#warning", "#pragma", "#undef",

    "int|", "long|", "double|", "float|", "char|", "unsigned|", "signed|", "void|", "short|", "auto|",
    "bool|", "size_t|", "enum|", "extern|", "auto|", "register|", "static|", "typedef|",
    "union|", "volatile|", "class|", "constexpr|", "explicit|", "inline|", "mutable|", "namespace|",
    "private|", "protected|", "public|", "template|", "thread_local|", "typename|", "virtual|",
    "const|", NULL
};

char *GO_HL_extensions[] = { ".go", NULL };
char *GO_HL_keywords[] = {
    "if", "else", "switch", "case", "func", "then", "for", "var", "type", "interface", "const", "range",
    "return", "struct", "default", "iota", "nil", "package", "import", "map", "break", "continue",

    "int|", "int8|", "int16|", "int32|", "int64|", "uint|", "uint8|", "uint16|", "uint32|", "uint64|",
    "float32|", "float64|", "byte|", "rune|", "bool|", "string|", "complex64|", "complex128|",
    "any|", "error|", "comparable|", NULL
};

char *PY_HL_extensions[] = { ".py", ".pyi", ".xpy", ".pyx",
                             ".pyw", ".ipynb", NULL };
char *PY_HL_keywords[] = {
    "and", "as", "assert", "break", "class", "continue", "def", "del", "elif", "else", "except", "exec",
    "finally", "for", "from", "global", "if", "import", "in", "is", "lambda", "not", "or", "pass", "print",
    "raise", "return", "try", "while", "with", "yield", "async", "await", "nonlocal", "range", "xrange",
    "reduce", "map", "filter", "all", "any", "sum", "dir", "abs", "breakpoint", "compile", "delattr",
    "divmod", "format", "eval", "getattr", "hasattr", "hash", "help", "id", "input", "isinstance",
    "issubclass", "len", "locals", "max", "min", "next", "open", "pow", "repr", "reversed", "round",
    "setattr", "slice", "sorted", "super", "vars", "zip", "__import__", "reload", "raw_input", "execfile",
    "file", "cmp", "basestring",

    "buffer|", "bytearray|", "bytes|", "complex|", "float|", "frozenset|", "int|", "list|", "long|", "None|",
    "set|", "str|", "chr|", "tuple|", "bool|", "False|", "True|", "type|", "unicode|", "dict|", "ascii|",
    "bin|", "callable|", "classmethod|", "enumerate|", "hex|", "oct|", "ord|", "iter|", "memoryview|",
    "object|", "property|", "staticmethod|", "unichr|", NULL
};

char *RUST_HL_extensions[] = { ".rs", NULL };
char *RUST_HL_keywords[] = {
    "as", "async", "await", "const", "crate", "dyn", "enum", "extern", "fn", "impl", "let",
    "mod", "move", "mut", "pub", "ref", "Self", "static", "struct", "super", "trait", "type",
    "union", "unsafe", "use", "where", "break", "continue", "else", "for", "if", "in", "loop",
    "match", "return", "while",

    "i8|", "i16|", "i32|", "i64|", "i128|", "isize|", "u8|", "u16|", "u32|", "u64|", "u128|", "usize|",
    "f32|", "f64|", "bool|", "char|", "Box|", "Option|", "Some|", "None|", "Result|", "Ok|", "Err|",
    "String|", "Vec|", "let|", "const|", "mod|", "struct|", "enum|", "trait|", "union|", "self|",
    "true|", "false|", NULL
};

char *SHELL_HL_extensions[] = { ".sh", ".bash", ".zsh", ".bashrc", ".zshrc",
                          ".profile", ".bash_profile",  NULL };
char *SHELL_HL_keywords[] = {
    "case", "esac", "if", "fi", "elif", "else", "then", "alias",
    "expr", "for", "in", "function", "return", "done",

    // Some of the most common shell utilities:
    "echo", "ls", "cat", "mkdir", "source", "touch", "printf",
    "write", "read", "command", "exit",

    "local|", "export|", "set|", "true|", "false|", NULL
};

/* HLDB stands for HighLighting DataBase, and contains
 * the settings and initialization for the syntax highlighting */
struct editorSyntax HLDB[] = {
    {
        "C/C++",
        C_HL_extensions,
        C_HL_keywords,
        "//", "/*", "*/",
        HL_HIGHLIGHT_NUMBERS | HL_HIGHLIGHT_STRINGS,
    },
    {
        "Golang",
        GO_HL_extensions,
        GO_HL_keywords,
        "//", "/*", "*/",
        HL_HIGHLIGHT_NUMBERS | HL_HIGHLIGHT_STRINGS,
    },
    {
        "Python",
        PY_HL_extensions,
        PY_HL_keywords,
        "#", NULL, NULL,
        HL_HIGHLIGHT_NUMBERS | HL_HIGHLIGHT_STRINGS,
    },
    {
        "Rust",
        RUST_HL_extensions,
        RUST_HL_keywords,
        "//", "/*", "*/",
        HL_HIGHLIGHT_NUMBERS | HL_HIGHLIGHT_STRINGS,
    },
    {
        "Shell",
        SHELL_HL_extensions,
        SHELL_HL_keywords,
        // Technically there are multiline shell comments,
        // but they conflict with other highlighting.
        "#", NULL, NULL,
        HL_HIGHLIGHT_NUMBERS | HL_HIGHLIGHT_STRINGS,
    }
};

#define HLDB_ENTRIES (sizeof(HLDB) / sizeof(*HLDB))

void editorSetStatusMessage(const char *fmt, ...);
void editorRefreshScreen();
char *editorPrompt(char *prompt, void (*callback)(char *, int));
int  evalLine(char *line);

/* ==================== Low level terminal handling ==================== */

void die(const char *s) {
    write(STDOUT_FILENO, "\x1b[2J", 4);
    write(STDOUT_FILENO, "\x1b[H", 3);

    perror(s);
    exit(1);
}

#define TERM getenv("TERM")

// This function and editorCloseBuffer() should work on most terminals.
void editorOpenBuffer() {
    if (!strncmp(TERM, "xterm", 5)) {
        write(STDOUT_FILENO, "\033[?1049h", 8);
    } else {
        write(STDOUT_FILENO, "\x1b[?47h", 6);
    }
}

void disableRawMode() {
    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &E.orig_termios) == -1)
        die("tcsetattr");
}

void enableRawMode() {
    if (tcgetattr(STDIN_FILENO, &E.orig_termios) == -1) die("tcgetattr");
    atexit(disableRawMode);

    struct termios raw = E.orig_termios;
    raw.c_iflag        &= ~(BRKINT | ICRNL | INPCK | ISTRIP | IXON);
    raw.c_oflag        &= ~(OPOST);
    raw.c_cflag        |= (CS8);
    raw.c_lflag        &= ~(ECHO | ICANON | IEXTEN | ISIG);
    raw.c_cc[VMIN]     = 0;
    raw.c_cc[VTIME]    = 1;

    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw) == -1) die("tcsetattr");
}

int editorReadKey() {
    int nread;
    unsigned char c;
    while ((nread = read(STDIN_FILENO, &c, 1)) != 1) {
        if (nread == -1 && errno != EAGAIN) die("read");
    }
    if (c != '\x1b') return (int)c;

    // This is probably the worst way to make ESC a regular
    // key but who uses ESC for their Meta key anyways?
    fd_set rfds;
    struct timeval tv;
    FD_ZERO(&rfds);
    FD_SET(STDIN_FILENO, &rfds);
    tv.tv_sec = 0;
    tv.tv_usec = 100000;

    if (select(STDIN_FILENO + 1, &rfds, NULL, NULL, &tv) <= 0) {
        return '\x1b';
    }

    unsigned char seq[3];
    if (read(STDIN_FILENO, &seq[0], 1) != 1) return '\x1b';

    if (seq[0] == '[') {
        if (read(STDIN_FILENO, &seq[1], 1) != 1) return '\x1b';
        if (seq[1] >= '0' && seq[1] <= '9') {
            if (read(STDIN_FILENO, &seq[2], 1) != 1) return '\x1b';
            if (seq[2] == '~') {
                switch (seq[1]) {
                    case '1': return HOME_KEY;
                    case '4': return END_KEY;
                    case '5': return PAGE_UP;
                    case '6': return PAGE_DOWN;
                    case '7': return HOME_KEY;
                    case '8': return END_KEY;
                }
            }
        } else {
            switch (seq[1]) {
                case 'A': return ARROW_UP;
                case 'B': return ARROW_DOWN;
                case 'C': return ARROW_RIGHT;
                case 'D': return ARROW_LEFT;
                case 'H': return HOME_KEY;
                case 'F': return END_KEY;
            }
        }
    } else if (seq[0] == 'O') {
        if (read(STDIN_FILENO, &seq[1], 1) != 1) return '\x1b';
        switch (seq[1]) {
            case 'H': return HOME_KEY;
            case 'F': return END_KEY;
        }
    } else {
        return (int)(seq[0] | META_MASK);
    }
    return '\x1b';
}

int getCursorPosition(int *rows, int *cols) {
    char buf[32];
    unsigned int i = 0;

    if (write(STDOUT_FILENO, "\x1b[6n", 4) != 4) return -1;

    while (i < sizeof(buf) - 1) {
        if (read(STDIN_FILENO, &buf[i], 1) != 1) break;
        if (buf[i] == 'R') break;
        i++;
    }
    buf[i] = '\0';

    if (buf[0] != '\x1b' || buf[1] != '[') return -1;
    if (sscanf(&buf[2], "%d;%d", rows, cols) != 2) return -1;

    return 0;
}

int getWindowSize(int *rows, int *cols) {
    struct winsize ws;

    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == -1 || ws.ws_col == 0) {
        if (write(STDOUT_FILENO, "\x1b[999C\x1b[999B", 12) != 12) return -1;
        return getCursorPosition(rows, cols);
    } else {
        *cols = ws.ws_col;
        *rows = ws.ws_row;
        return 0;
    }
}

/* ==================== Syntax Highlighting ==================== */

int is_separator(int c) {
    return isspace(c) || c == '\0' || strchr(",.()+-/*^=@#~&%$`´<>[]{}!\\:|;?", c) != NULL;
}

void editorUpdateSyntax(erow *row) {
    row->hl = realloc(row->hl, row->rsize);
    memset(row->hl, HL_NORMAL, row->rsize);

    if (E.syntax == NULL) return;

    char **keywords = E.syntax->keywords;

    char *scs = E.syntax->singleline_comment_start;
    char *mcs = E.syntax->multiline_comment_start;
    char *mce = E.syntax->multiline_comment_end;

    int scs_len = scs ? strlen(scs) : 0;
    int mcs_len = mcs ? strlen(mcs) : 0;
    int mce_len = mce ? strlen(mce) : 0;

    int prev_sep   = 1;
    int in_string  = 0;
    int in_comment = (row->idx > 0 && E.row[row->idx - 1].hl_open_comment);

    int i = 0;
    while (i < row->rsize) {
        char c = row->render[i];
        unsigned char prev_hl = (i > 0) ? row->hl[i - 1] : HL_NORMAL;

        if (scs_len && !in_string && !in_comment) {
            if (!strncmp(&row->render[i], scs, scs_len)) {
                memset(&row->hl[i], HL_COMMENT, row->rsize - i);

                // Look for TODO inside the comment.
                for (int j = i; j <= row->rsize - 4; j++) {
                    if (strncmp(&row->render[j], "TODO", 4) == 0) {
                        memset(&row->hl[j], HL_TODO, 4);
                    }
                }

                break;
            }
        }

        if (mcs_len && mce_len && !in_string) {
            if (in_comment) {
                row->hl[i] = HL_MLCOMMENT;

                if (!strncmp(&row->render[i], "TODO", 4)) {
                    memset(&row->hl[i], HL_TODO, 4);
                    i += 4;
                    continue;
                }

                if (!strncmp(&row->render[i], mce, mce_len)) {
                    memset(&row->hl[i], HL_MLCOMMENT, mce_len);
                    i          += mce_len;
                    in_comment = 0;
                    prev_sep   = 1;
                    continue;
                } else {
                    i++;
                    continue;
                }
            } else if (!strncmp(&row->render[i], mcs, mcs_len)) {
                memset(&row->hl[i], HL_MLCOMMENT, mcs_len);
                i          += mcs_len;
                in_comment = 1;
                continue;
            }
        }

        if (E.syntax->flags & HL_HIGHLIGHT_STRINGS) {
            if (in_string) {
                row->hl[i] = HL_STRING;
                if (c == '\\' && i + 1 < row->rsize) {
                    row->hl[i + 1] = HL_STRING;
                    i += 2;
                    continue;
                }
                if (c == in_string) in_string = 0;
                i++;
                prev_sep = 1;
                continue;
            } else {
                if (c == '"' || c == '\'') {
                    in_string = c;
                    row->hl[i] = HL_STRING;
                    i++;
                    continue;
                }
            }
        }

        if (E.syntax->flags & HL_HIGHLIGHT_NUMBERS) {
            if ((isdigit(c) && (prev_sep || prev_hl == HL_NUMBER)) ||
                    ((c == '.' || tolower(c) == 'x' || tolower(c) == 'a' ||
                    tolower(c) == 'b' || tolower(c) == 'c' || tolower(c) == 'd' ||
                    tolower(c) == 'e' || tolower(c) == 'f') && prev_hl == HL_NUMBER)) {
                row->hl[i] = HL_NUMBER;
                i++;
                prev_sep = 0;
                continue;
            }
        }

        if (prev_sep) {
            int j;
            for (j = 0; keywords[j]; j++) {
                int klen = strlen(keywords[j]);
                int kw2 = keywords[j][klen - 1] == '|';
                if (kw2) klen--;

                if (!strncmp(&row->render[i], keywords[j], klen) &&
                        is_separator(row->render[i + klen])) {
                    memset(&row->hl[i], kw2 ? HL_KEYWORD2 : HL_KEYWORD1, klen);
                    i += klen;
                    break;
                }
            }
            if (keywords[j] != NULL) {
                prev_sep = 0;
                continue;
            }
        }

        prev_sep = is_separator(c);
        i++;
    }

    int changed = (row->hl_open_comment != in_comment);
    row->hl_open_comment = in_comment;
    if (changed && row->idx + 1 < E.numrows)
        editorUpdateSyntax(&E.row[row->idx + 1]);
}

int editorSyntaxToColour(int hl) {
    switch (hl) {
    case HL_COMMENT:
    case HL_MLCOMMENT: return T.hl_com;
    case HL_KEYWORD1:  return T.hl_kw1;
    case HL_KEYWORD2:  return T.hl_kw2;
    case HL_STRING:    return T.hl_str;
    case HL_NUMBER:    return T.hl_num;
    case HL_MATCH:     return T.hl_find;
    case HL_TODO:
    default:           return T.hl_nil;
    }
}

void editorSelectSyntaxHighlight() {
    E.syntax = NULL;
    if (E.filename == NULL) return;

    char *ext = strrchr(E.filename, '.');

    for (unsigned int j = 0; j < HLDB_ENTRIES; j++) {
        struct editorSyntax *s = &HLDB[j];
        unsigned int i = 0;
        while (s->filematch[i]) {
            int is_ext = (s->filematch[i][0] == '.');
            if ((is_ext && ext && !strcmp(ext, s->filematch[i])) ||
                    (!is_ext && strstr(E.filename, s->filematch[i]))) {
                E.syntax = s;

                int filerow;
                for (filerow = 0; filerow < E.numrows; filerow++) {
                    editorUpdateSyntax(&E.row[filerow]);
                }

                return;
            }
            i++;
        }
    }
}

/* ==================== Row Operations ==================== */

int editorRowCxToRx(erow *row, int cx) {
    int rx = 0;
    int j;
    for (j = 0; j < cx; j++) {
        if (row->chars[j] == '\t')
            rx += (E.tab_stop - 1) - (rx % E.tab_stop);
        rx++;
    }
    return rx;
}

int editorRowRxToCx(erow *row, int rx) {
    int cur_rx = 0;
    int cx;
    for (cx = 0; cx < row->size; cx++) {
        if (row->chars[cx] == '\t')
            cur_rx += (E.tab_stop - 1) - (cur_rx % E.tab_stop);
        cur_rx++;

        if (cur_rx > rx) return cx;
    }
    return cx;
}

void editorUpdateRow(erow *row) {
    int tabs = 0;
    int j;
    for (j = 0; j < row->size; j++)
        if (row->chars[j] == '\t') tabs++;

    free(row->render);
    row->render = malloc(row->size + tabs*(E.tab_stop - 1) + 1);

    int idx = 0;
    for (j = 0; j < row->size; j++) {
        if (row->chars[j] == '\t') {
            row->render[idx++] = ' ';
            while (idx % E.tab_stop != 0) row->render[idx++] = ' ';
        } else {
            row->render[idx++] = row->chars[j];
        }
    }
    row->render[idx] = '\0';
    row->rsize = idx;

    editorUpdateSyntax(row);
}

void editorInsertRow(int at, char *s, size_t len) {
    if (at < 0 || at > E.numrows) return;

    E.row = realloc(E.row, sizeof(erow) * (E.numrows + 1));
    memmove(&E.row[at + 1], &E.row[at], sizeof(erow) * (E.numrows - at));
    for (int j = at + 1; j <= E.numrows; j++) E.row[j].idx++;

    E.row[at].idx   = at;
    E.row[at].size  = len;
    E.row[at].chars = malloc(len + 1);
    memcpy(E.row[at].chars, s, len);
    E.row[at].chars[len] = '\0';

    E.row[at].rsize           = 0;
    E.row[at].render          = NULL;
    E.row[at].hl              = NULL;
    E.row[at].hl_open_comment = 0;
    editorUpdateRow(&E.row[at]);

    E.numrows++;
    E.dirty++;
}

void editorFreeRow(erow *row) {
    free(row->render);
    free(row->chars);
    free(row->hl);
}

void editorDelRow(int at) {
    if (at < 0 || at >= E.numrows) return;
    editorFreeRow(&E.row[at]);
    memmove(&E.row[at], &E.row[at + 1], sizeof(erow) * (E.numrows - at - 1));
    for (int j = at; j < E.numrows - 1; j++) E.row[j].idx--;
    E.numrows--;
    E.dirty++;
}

void editorRowInsertChar(erow *row, int at, int c) {
    if (at < 0 || at > row->size) at = row->size;
    row->chars = realloc(row->chars, row->size + 2);
    memmove(&row->chars[at + 1], &row->chars[at], row->size - at + 1);
    row->size++;
    row->chars[at] = c;
    editorUpdateRow(row);
    E.dirty++;
}

void editorRowAppendString(erow *row, char *s, size_t len) {
    row->chars = realloc(row->chars, row->size + len + 1);
    memcpy(&row->chars[row->size], s, len);
    row->size += len;
    row->chars[row->size] = '\0';
    editorUpdateRow(row);
    E.dirty++;
}

void editorRowDelChar(erow *row, int at) {
    if (at < 0 || at >= row->size) return;
    memmove(&row->chars[at], &row->chars[at + 1], row->size - at);
    row->size--;
    editorUpdateRow(row);
    E.dirty++;
}

/* ==================== Editor Operations ==================== */

void editorInsertChar(int c) {
    if (E.cy == E.numrows) {
        editorInsertRow(E.numrows, "", 0);
    }
    editorRowInsertChar(&E.row[E.cy], E.cx, c);
    E.cx++;
}

void editorInsertNewline() {
    if (E.cx == 0) {
        editorInsertRow(E.cy, "", 0);
        if (E.numrows == 1) editorInsertRow(E.numrows, "", 0);
    } else {
        erow *row = &E.row[E.cy];
        editorInsertRow(E.cy + 1, &row->chars[E.cx], row->size - E.cx);
        row                   = &E.row[E.cy];
        row->size             = E.cx;
        row->chars[row->size] = '\0';
        editorUpdateRow(row);
    }
    E.cy++;
    E.cx = 0;
}

void editorDelChar() {
    if (E.cy == E.numrows ||
       (E.cx == 0 && E.cy == 0)) return;

    erow *row = &E.row[E.cy];
    if (E.cx > 0) {
        editorRowDelChar(row, E.cx - 1);
        E.cx--;
    } else {
        E.cx = E.row[E.cy - 1].size;
        editorRowAppendString(&E.row[E.cy - 1], row->chars, row->size);
        editorDelRow(E.cy);
        E.cy--;
    }
}

/* ==================== I/O ==================== */

char *editorRowsToString(int *buflen) {
    int totlen = 0;
    int j;
    for (j = 0; j < E.numrows; j++)
        totlen += E.row[j].size + 1;
    *buflen = totlen;

    char *buf = malloc(totlen);
    char *p = buf;
    for (j = 0; j < E.numrows; j++) {
        memcpy(p, E.row[j].chars, E.row[j].size);
        p += E.row[j].size;
        *p = '\n';
        p++;
    }

    return buf;
}

static int in_editor = 0;

void editorOpen(char *filename) {
    free(E.filename);
    E.filename = strdup(filename);

    editorSelectSyntaxHighlight();

    FILE *fp = fopen(E.filename, "r");
    if (!fp) {
        perror("[ERROR] The requested file could not be opened.");
        return;
    }

    char *line = NULL;
    size_t linecap = 0;
    ssize_t linelen;
    while ((linelen = getline(&line, &linecap, fp)) != -1) {
        while (linelen > 0 && (line[linelen - 1] == '\n' ||
                               line[linelen - 1] == '\r'))
            linelen--;
        editorInsertRow(E.numrows, line, linelen);
    }
    free(line);
    fclose(fp);
    E.dirty = 0;
}

void editorSave() {
    if (E.filename == NULL) {
        E.filename = editorPrompt("Save as: %s (ESC to cancel)", NULL);
        if (E.filename == NULL) {
            editorSetStatusMessage("Save aborted");
            return;
        }
        editorSelectSyntaxHighlight();
    }

    int len;
    char *buf = editorRowsToString(&len);

    int fd = open(E.filename, O_RDWR | O_CREAT, 0644);
    if (fd != -1) {
        if (ftruncate(fd, len) != -1) {
            if (write(fd, buf, len) == len) {
                close(fd);
                free(buf);
                E.dirty = 0;
                editorSetStatusMessage("%d bytes written to disk", len);
                return;
            }
        }
        close(fd);
    }

    free(buf);
    editorSetStatusMessage("[ERROR] Can't save! I/O error: %s", strerror(errno));
}

void editorFindCallback(char *query, int key) {
    static int last_match = -1;
    static int direction  = 1;

    static int saved_hl_line;
    static char *saved_hl = NULL;

    if (saved_hl) {
        memcpy(E.row[saved_hl_line].hl, saved_hl, E.row[saved_hl_line].rsize);
        free(saved_hl);
        saved_hl = NULL;
    }

    if (key == '\r' || key == '\x1b') {
        last_match = -1;
        direction  = 1;
        return;
    } else if (key == ARROW_RIGHT || key == ARROW_DOWN) {
        direction = 1;
    } else if (key == ARROW_LEFT || key == ARROW_UP) {
        direction = -1;
    } else {
        last_match = -1;
        direction  = 1;
    }

    if (last_match == -1) direction = 1;
    int current = last_match;
    int i;
    for (i = 0; i < E.numrows; i++) {
        current += direction;
        if (current == -1) current = E.numrows - 1;
        else if (current == E.numrows) current = 0;

        erow *row = &E.row[current];
        char *match = strstr(row->render, query);
        if (match) {
            last_match = current;
            E.cy     = current;
            E.cx     = editorRowRxToCx(row, match - row->render);
            E.rowoff = E.numrows;

            saved_hl_line = current;
            saved_hl      = malloc(row->rsize);
            memcpy(saved_hl, row->hl, row->rsize);
            memset(&row->hl[match - row->render], HL_MATCH, strlen(query));
            break;
        }
    }
}

void editorFind() {
    int saved_cx     = E.cx;
    int saved_cy     = E.cy;
    int saved_coloff = E.coloff;
    int saved_rowoff = E.rowoff;

    char *query = editorPrompt("Search: %s (Use ESC/Arrows/Enter)",
                               editorFindCallback);

    if (query) {
        free(query);
    } else {
        E.cx     = saved_cx;
        E.cy     = saved_cy;
        E.coloff = saved_coloff;
        E.rowoff = saved_rowoff;
    }
}

/* ==================== Terminal Update =================== */

/* We define a very simple "append buffer" structure, that is an heap
 * allocated string where we can append to. This is useful in order to
 * write all the escape sequences in a buffer and flush them to the standard
 * output in a single call, to avoid flickering effects. */
struct abuf {
    char *b;
    int len;
};

#define ABUF_INIT {NULL, 0}

void abAppend(struct abuf *ab, const char *s, int len) {
    char *app = realloc(ab->b, ab->len + len);

    if (app == NULL) return;
    memcpy(&app[ab->len], s, len);
    ab->b = app;
    ab->len += len;
}

void abFree(struct abuf *ab) {
    free(ab->b);
}

void editorCloseBuffer() {
    if (!strncmp(TERM, "xterm", 5)) {
        write(STDOUT_FILENO, "\033[?1049l", 8);
    } else {
        write(STDOUT_FILENO, "\x1b[?47l", 6);
    }
}

void editorScroll() {
    E.rx = 0;
    if (E.cy < E.numrows) {
        E.rx = editorRowCxToRx(&E.row[E.cy], E.cx);
    }

    if (E.cy < E.rowoff) {
        E.rowoff = E.cy;
    }
    if (E.cy >= E.rowoff + E.screenrows) {
        E.rowoff = E.cy - E.screenrows + 1;
    }
    if (E.rx < E.coloff) {
        E.coloff = E.rx;
    }
    if (E.rx >= E.coloff + E.screencols) {
        E.coloff = E.rx - E.screencols + 1;
    }
    if (E.rx >= E.coloff + E.screencols - E.linenum_padding - 1) {
        E.coloff = E.rx - E.screencols + E.linenum_padding + 2;
    }
}

// vinerc option
static int show_empty_lines = 1;

// The original kilo only had one line of centered text so it didn't need
// to worry about this. 
void editorDisplayCenteredText(char text[], int text_len, struct abuf *ab) {
    if (text_len > E.screencols) text_len = E.screencols;

    int padding = 0;
    padding = (E.screencols - text_len) / 2;

    int rpadding = E.screencols - (padding + text_len);

    if (padding && show_empty_lines) {
        abAppend(ab, (show_empty_lines) ? "~" : " ", 1);
        padding--;
    }

    while (padding--) abAppend(ab, " ", 1);

    char text_fg_start[128];
    int text_fg_start_len = snprintf(text_fg_start, sizeof(text_fg_start), "\x1b[%dm", T.hl_nil);

    char text_fg_end[128];
    int text_fg_end_len = snprintf(text_fg_end, sizeof(text_fg_end), "\x1b[%dm", T.hl_lnum);

    abAppend(ab, text_fg_start, text_fg_start_len);
    abAppend(ab, text, text_len);
    abAppend(ab, text_fg_end, text_fg_end_len);

    while (rpadding--) abAppend(ab, " ", 1);
}

char *welcome[] = {
    "VINE - Very INtuitive Editor",
    "",
    "Version " VINE_VERSION,
    "Made with <3 by Salmon",
    "Licensed under the BSD-2-Clause license",
    "Type <C-h> for a tutorial"
};


void editorDrawRows(struct abuf *ab) {
    int y;
    for (y = 0; y < E.screenrows; y++) {
        char bg[16];
        snprintf(bg, 16, "\x1b[%dm", T.hl_bg);
        abAppend(ab, bg, strlen(bg));

        char fg[16];
        snprintf(fg, 16, "\x1b[%dm", T.hl_lnum);
        abAppend(ab, fg, strlen(fg));

        int filerow = y + E.rowoff;
        if (filerow >= E.numrows) {
            if (E.numrows == 0 && y == E.screenrows / 3 + (int)(sizeof(welcome) / sizeof(welcome[0])) / 2) {
                for (size_t i = 0; i < sizeof(welcome) / sizeof(welcome[0]); i++) {
                    editorDisplayCenteredText(welcome[i], strlen(welcome[i]), ab);
                    if (i != (sizeof(welcome) / sizeof(welcome[0])) - 1) abAppend(ab, "\r\n", 2);
                }
            } else {
                if (show_empty_lines) abAppend(ab, "~", 1); 
            }
        } else {
            char linenum[32];
            int linenum_len = snprintf(linenum, sizeof(linenum), "%*d ", E.linenum_padding, filerow + 1);
            if (linenum_len > E.linenum_padding + 1) {
                linenum_len = E.linenum_padding + 1;
            }

            abAppend(ab, linenum, linenum_len);

            int len = E.row[filerow].rsize - E.coloff;
            if (len < 0) len = 0;
            if (len > E.screencols - linenum_len) len = E.screencols - linenum_len;

            char *c = &E.row[filerow].render[E.coloff];
            unsigned char *hl = &E.row[filerow].hl[E.coloff];
            int current_color = -1;
            int j;
            for (j = 0; j < len; j++) {
                if (iscntrl(c[j])) {
                    char fg[16];
                    snprintf(fg, sizeof(fg), "\x1b[%dm", T.hl_nil);
                    abAppend(ab, fg, strlen(fg));

                    char sym = (c[j] <= 26) ? '@' + c[j] : '?';

                    abAppend(ab, "\x1b[7m", 4);
                    abAppend(ab, &sym, 1);
                    abAppend(ab, "\x1b[m", 3);

                    current_color = -1;
                } else {
                    int color = editorSyntaxToColour(hl[j]);

                    if (hl[j] == HL_TODO) {
                        char todo_fmt[32];
                        int todo_len = snprintf(todo_fmt, sizeof(todo_fmt),
                                                "\x1b[%d;%dm", BLACK, BG_YELLOW);
                        abAppend(ab, todo_fmt, todo_len);
                    } else {
                        if (color != current_color || hl[j - 1] == HL_TODO) {
                            char buf[32];

                            int clen = snprintf(buf, sizeof(buf),
                                                "\x1b[%d;%dm", color, T.hl_bg);

                            abAppend(ab, buf, clen);
                            current_color = color;
                        }
                    }

                    abAppend(ab, &c[j], 1);
                }
            }
            char clear_buf[32];
            int clear_buf_len = snprintf(clear_buf, sizeof(clear_buf),
                                        "\x1b[%dm", T.hl_bg);
            abAppend(ab, clear_buf, clear_buf_len);
        }

        abAppend(ab, "\x1b[K", 3);
        abAppend(ab, "\r\n", 2);
    }
}

int is_readable(char *filename) {
    return (access(filename, R_OK) == 0);
}

int is_writeable(char *filename) {
    return (access(filename, W_OK) == 0);
}

void editorDrawStatusBar(struct abuf *ab) {
    abAppend(ab, "\x1b[7m", 4);
    char status[80], rstatus[80];

    char fg[16];
    snprintf(fg, 16, "\x1b[%dm", T.hl_statbar);
    abAppend(ab, fg, 5);

    char *displayed_filename = E.filename;

    // Let's not show the help filename, it looks bad.
    if (displayed_filename && !strcmp(displayed_filename, VINE_HELP_FILE))
        displayed_filename = "TUTORIAL SCREEN";

    // if the someone enters a too long filename we replace the last
    // 3 chars with '.'.
    if (displayed_filename && strlen(displayed_filename) > 32) {
        for (int i = 29; i < 32; i++)
            displayed_filename[i] = '.';
    }

    int percent_trough_file = (E.cy == 0 || E.numrows == 0) ? \
        0 : round((double)((E.cy + 1) / (double)(E.numrows)) * 100.0); 

    if (E.cy + 1 > E.numrows) percent_trough_file = 100;

    int len = snprintf(status, sizeof(status), "%.32s - %d lines%s%s ",
                       displayed_filename ? displayed_filename : "[No Name]", E.numrows,
                       E.dirty ? " [+]" : "",
                       (!is_writeable(E.filename) && is_readable(E.filename)) ? " [readonly]" : "");
    int rlen = snprintf(rstatus, sizeof(rstatus), " %s | %d/%d (%d%%) | Column: %d",
                        E.syntax ? E.syntax->filetype : "[No FT]",
                        E.cy + 1, E.numrows, percent_trough_file, E.cx + 1);
    if (len > E.screencols) len = E.screencols;
    abAppend(ab, status, len);
    while (len < E.screencols) {
        if (E.screencols - len == rlen) {
            abAppend(ab, rstatus, rlen);
            break;
        } else {
            abAppend(ab, " ", 1);
            len++;
        }
    }
    abAppend(ab, "\x1b[m", 3);
    abAppend(ab, "\r\n", 2);
}

void editorDrawMessageBar(struct abuf *ab) {
    abAppend(ab, "\x1b[K", 3);
        
    char bg[16];
    snprintf(bg, 16, "\x1b[%dm", T.hl_bg);
    abAppend(ab, bg, strlen(bg));

    char fg[16];
    snprintf(fg, 16, "\x1b[%dm", T.hl_nil);
    abAppend(ab, fg, strlen(fg));

    int msglen = strlen(E.statusmsg);
    if (msglen > E.screencols) msglen = E.screencols;
    if (msglen && time(NULL) - E.statusmsg_time < 5) {
        abAppend(ab, E.statusmsg, msglen);
        for (int i = 0; i < (E.screencols - msglen); ++i) abAppend(ab, " ", 1);
        return;
    } else for (int i = 0; i < (E.screencols); ++i) abAppend(ab, " ", 1);

}

void editorRefreshScreen() {
  editorScroll();

  struct abuf ab = ABUF_INIT;

  abAppend(&ab, "\x1b[?25l", 6);
  abAppend(&ab, "\x1b[H", 3);

  // We need to do this before editorDrawRows because if not
  // then it would ALWAYS read the default E.linenum_padding.
  int linenum_len = snprintf(NULL, 0, "%d", E.numrows);
  if (linenum_len < E.linenum_padding) linenum_len = E.linenum_padding;
  else if (linenum_len > E.linenum_padding) E.linenum_padding = linenum_len;


  editorDrawRows(&ab);
  editorDrawStatusBar(&ab);
  editorDrawMessageBar(&ab);

  char buf[32];
  snprintf(buf, sizeof(buf), "\x1b[%d;%dH", (E.cy - E.rowoff) + 1,
                                            (E.rx - E.coloff) + linenum_len + 2);
  abAppend(&ab, buf, strlen(buf));

  abAppend(&ab, "\x1b[?25h", 6);

  write(STDOUT_FILENO, ab.b, ab.len);
  abFree(&ab);
}


void editorSetStatusMessage(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(E.statusmsg, sizeof(E.statusmsg), fmt, ap);
    va_end(ap);
    E.statusmsg_time = time(NULL);
}

char *editorPrompt(char *prompt, void (*callback)(char *, int)) {
    size_t bufsize = 128;
    char *buf = malloc(bufsize);

    size_t buflen = 0;
    buf[0] = '\0';

    int prev_chars = 0;
    for (int i = 0; i < (int)strlen(prompt); i++) {
        if (prompt[i] == '%') {
            prev_chars = i;
            break;
        }
    }

    if (prev_chars == 0) return NULL;

    while (1) {
        editorSetStatusMessage(prompt, buf);
        editorRefreshScreen();

        char cursor_move[128];
        int cursor_move_len = snprintf(cursor_move, sizeof(cursor_move),
            "\033[%d;%luH", E.screenrows + 2, prev_chars + buflen + 1);
        write(STDOUT_FILENO, cursor_move, cursor_move_len);

        int c = editorReadKey();
        if (c == CTRL_KEY('x') || c == BACKSPACE) {
            if (buflen != 0) buf[--buflen] = '\0';
        } else if (c == '\x1b') {
            editorSetStatusMessage("");
            if (callback) callback(buf, c);
            free(buf);
            return NULL;
        } else if (c == '\r') {
            write(STDOUT_FILENO, "\033[0;0H", 6);

            if (buflen != 0) {
                editorSetStatusMessage("");
                if (callback) callback(buf, c);
                return buf;
            }
        } else if (!iscntrl(c) && c < 128) {
            if (buflen == bufsize - 1) {
                bufsize *= 2;
                buf = realloc(buf, bufsize);
            }
            buf[buflen++] = c;
            buf[buflen] = '\0';
        }

        if (callback) callback(buf, c);
    }
}

// This is to save the cursor position (duh) to not reset
// to E.cx after the line is changed
int saved_cursor_pos = 0;

void editorMoveCursor(int key) {
    erow *row = (E.cy >= E.numrows) ? NULL : &E.row[E.cy];

    switch (key) {
    case ARROW_LEFT:
        if (E.cx != 0) {
            E.cx--;
        } else if (E.cy > 0) {
            E.cy--;
            E.cx = E.row[E.cy].size;
        }
        saved_cursor_pos = E.cx;
        break;
    case ARROW_RIGHT:
        if (row && E.cx < row->size) {
            E.cx++;
        } else if (row && E.cx == row->size) {
            if (E.cy + 1 < E.numrows) {
                E.cx = 0;
                E.cy++;
            }
        }
        saved_cursor_pos = E.cx;
        break;
    case ARROW_UP:
        if (E.cy != 0) {
            E.cy--;
        }
        if (saved_cursor_pos >= E.cx) {
            E.cx = saved_cursor_pos;
        }
        break;
    case ARROW_DOWN:
        if (E.cy + 1 < E.numrows) {
            E.cy++;
        }
        if (saved_cursor_pos >= E.cx) {
            E.cx = saved_cursor_pos;
        }
        break;
    }

    row = (E.cy >= E.numrows) ? NULL : &E.row[E.cy];
    int rowlen = row ? row->size : 0;
    if (E.cx > rowlen) {
        E.cx = rowlen;
    }
}

int index_of_c(char c, char *s) {
    for (size_t i = 0; i < strlen(s); i++) {
        if (c == s[i]) return i;
    }
    return -1;
}

enum {
    FORWARD,
    BACKWARD
};

void editorNavigateWord(int direction) {
    if (E.row == NULL)
        return;

    erow cur_row = E.row[E.cy];

    int pos = E.cx;
    int times_moved = 0;

    if (cur_row.size == 0) return;

    int has_match = 0;
    while (!has_match) {
        if (pos == -1 || pos > cur_row.size) {
            has_match = 1;
            break;
        }

        times_moved++;

        if (direction == FORWARD)  pos++;
        if (direction == BACKWARD) pos--;

        if ((is_separator(cur_row.chars[pos]) || cur_row.chars[pos] == '\r') && times_moved > 1) {
            has_match = 1;
        }
    }
    if (!has_match) return;

    for (int i; i < times_moved; i++)
        editorMoveCursor((direction == FORWARD) ? ARROW_RIGHT : ARROW_LEFT);
}

static char *opening_pair = "([{\"'";
static char *closing_pair = ")]}\"'";

int is_opening_pair(char c) {
    for (size_t i = 0; i < strlen(opening_pair); i++) {
        if (c == opening_pair[i])
            return 1;
    }
    return 0;
}

int is_closing_pair(char c) {
    for (size_t i = 0; i < strlen(closing_pair); i++) {
        if (c == closing_pair[i])
            return 1;
    }
    return 0;
}

void editorMatchPair(char first) {
    for (size_t i = 0; i < strlen(opening_pair); i++) {
        if (first == opening_pair[i])
            editorInsertChar(closing_pair[i]);
    }
    E.cx--;
}

int editorHandleClosingPair(char c) {
    char next = E.row[E.cy].chars[E.cx];

    if (index_of_c(next, closing_pair) == -1 || index_of_c(c, closing_pair) == -1) return 0;

    if (index_of_c(next, closing_pair) == index_of_c(c, closing_pair)) {
        E.cx++;
        return 1;
    }

    return 0;
}


// is_digit but for an entire string
int is_number(char *str) {
    for (size_t i = 0; i < strlen(str); i++) {
        if (!isdigit(str[i]))
            return 0;
    }

    return 1;
}

static int auto_pair = 0;

void editorDelMatchingBraces(char c) {
    if (!auto_pair || E.cx == 0) return;

    char local_opening_pair = E.row[E.cy].chars[E.cx - 1];
    char local_closing_pair = E.row[E.cy].chars[E.cx];

    if (is_opening_pair(local_opening_pair) && c == BACKSPACE) {
        int opening_index = index_of_c(local_opening_pair, opening_pair);
        int closing_index = index_of_c(local_closing_pair, closing_pair);

        if (opening_index == -1 || closing_index == -1) return;

        if (opening_index == closing_index) {
            editorMoveCursor(ARROW_RIGHT);
            editorDelChar();
        }
    }
}

void editorQuoteInsert() {
    char c = editorReadKey();

    editorInsertChar(c);
}

// I still can't decide if these editorHandleCtrl functions
// are cluttery or actually good coding philosophy.

void editorHandleCtrlC(char c) {
    switch (c) {
        case CTRL_KEY('c'): {
            char *cmd = editorPrompt("CMD: %s", NULL); 
            if (cmd == NULL) break;

            evalLine(cmd);
            break;
        }
        case CTRL_KEY('s'): {
            char *cmd  = editorPrompt("CMD: %s", NULL);
            if (cmd == NULL) break;

            disableRawMode();
            editorCloseBuffer();

            int stat = system(cmd);

            printf("Exit code: %d\n", stat);
            printf("Press ENTER to continue...");

            getchar();
            
            enableRawMode();
            editorOpenBuffer();

            break;
        }
    }
}

void editorHandleCtrlX(char c) {
    switch (c) {
    case CTRL_KEY('c'):
        if (E.dirty) {
            char *yes_no = editorPrompt("[WARNING] File has unsaved changes."
                    " Quit anyways? [y/N] %s", NULL);
            if (yes_no == NULL || yes_no[0] != 'y') return;
        }
        write(STDOUT_FILENO, "\x1b[2J", 4);
        write(STDOUT_FILENO, "\x1b[0m", 4);
        write(STDOUT_FILENO, "\x1b[H", 3);
        
        editorCloseBuffer();

        exit(0);
        break;

    case CTRL_KEY('s'):
        editorSave();
        break;

    case CTRL_KEY('f'): {
        char *fname = editorPrompt("Open: %s", NULL);

        if (fname == NULL) break;

        initEditor(); // We need to re-init as to get a clean slate

        editorOpen(fname);
        editorSetStatusMessage("Successfully opened file \"%s\".", fname);

        break;
    }
    }
}

int is_meta(unsigned char c) {
    return (c & 0x80) != 0;
}

// config opt
static int tab_expand = 0;

void editorProcessKeypress() {
    int c = editorReadKey();

    switch (c) {
    case '\r':
        editorInsertNewline();
        break;

    case '\t':
        if (!tab_expand) {
            editorInsertChar('\t');
            break;
        }

        for (int i = 0; i < E.tab_stop; i++)
            editorInsertChar(' ');
        break;

    case CTRL_KEY('x'): {
        int ctrl_x_key = editorReadKey();
        editorHandleCtrlX(ctrl_x_key);

        break;
    }

    // 'c', in this context, stands for "command"
    case CTRL_KEY('c'): {
        int ctrl_c_key = editorReadKey();
        editorHandleCtrlC(ctrl_c_key);

        break;
    }

    case CTRL_KEY('z'):
        editorCloseBuffer();
        kill(0, SIGTSTP);
        break;

    case CTRL_KEY('q'):
        editorQuoteInsert();

        break;

    case META_KEY('g'): {
        char *line  = editorPrompt("Goto: %s", NULL);

        if (line == NULL) break;

        if (!is_number(line)) {
            editorSetStatusMessage("Not a number!");
            return;
        }
        
        if (atoi(line) > E.numrows) E.cy = E.numrows;
        else if (atoi(line) < 1) E.cy = 0;
        else E.cy = atoi(line) - 1;

        break;
    }

    case CTRL_KEY('a'):
        E.cx = 0;
        break;

    case CTRL_KEY('e'):
        if (E.cy < E.numrows)
            E.cx = E.row[E.cy].size;
        break;

    case META_KEY('a'):
        E.cy = 0;
        break;

    case META_KEY('e'):
        E.cy = E.numrows - 1;
        break;

    case CTRL_KEY('k'):
        editorDelRow(E.cy);
        break;

    case CTRL_KEY('s'):
        editorFind();
        break;

    case META_KEY('r'):
        if (getWindowSize(&E.screenrows, &E.screencols) == -1) die("getWindowSize");
        E.screenrows -= 2;

        break;

    case CTRL_KEY('h'): {
        initEditor();
        editorOpen(VINE_HELP_FILE);

        break;
    }

    case META_KEY('f'):
    case META_KEY('b'):
        editorNavigateWord((c == META_KEY('f')) ? FORWARD: BACKWARD);
        break;

    case BACKSPACE:
    case CTRL_KEY('d'):
        if (c == CTRL_KEY('d')) {
            editorMoveCursor(ARROW_RIGHT);
            goto d_jmp;
        }

        editorDelMatchingBraces(c);

        d_jmp:

        editorDelChar();

        break;

    case PAGE_UP:
    case PAGE_DOWN:
    {
        if (c == PAGE_UP) {
            E.cy = E.rowoff;
        } else if (c == PAGE_DOWN) {
            E.cy = E.rowoff + E.screenrows - 1;
            if (E.cy > E.numrows) E.cy = E.numrows;
        }

        int times = E.screenrows;
        while (times--)
            editorMoveCursor(c == PAGE_UP ? ARROW_UP : ARROW_DOWN);
    }
    break;

    case ARROW_UP:
    case ARROW_DOWN:
    case ARROW_LEFT:
    case ARROW_RIGHT:
        editorMoveCursor(c);
        break;

    case '(':
    case '[':
    case '{':
        editorInsertChar(c);

        if (auto_pair)
            editorMatchPair(c);

        break;

    case ')':
    case ']':
    case '}':
        if (!editorHandleClosingPair(c))
            editorInsertChar(c);

        break;

    case '"':
    case '\'':
        if (editorHandleClosingPair(c))
            break;

        editorInsertChar(c);

        if (auto_pair)
            editorMatchPair(c);

        break;

    case CTRL_KEY('l'):
    case '\x1b':
        break;

    default:
        if (!iscntrl(c) && !is_meta(c))
            editorInsertChar(c);
        break;
    }
}

/* ==================== Config ==================== */

void remove_spaces(char* s) {
    char *d = s;
    do {
        while (*d == ' ') {
            ++d;
        }
    } while ((*s++ = *d++));
}

int starts_with(const char *s, const char *prefix) {
    size_t n = strlen(prefix);
    return strncmp(s, prefix, n) == 0;
}

static int parser_at_linenum = 1;

void handleConfigError(char *emsg) {
    if (!in_editor) {
        printf("Error when parsing config file:\n");
        printf("Line %d:\n", parser_at_linenum);
        printf("%s\n", emsg);
        printf("Press ENTER to continue...");

        getchar();    
        
        return;
    }

    editorSetStatusMessage("ERROR: %s", emsg);
}

#define str_to_bool(s)  \
    (!(strcmp(s, "true")) ? 1 : \
        !(strcmp(s, "false")) ? 0 : -1)

struct themeKeyVal {
    char *key;
    struct editorTheme value;
};

struct themeKeyVal theme_lookup_table[] = {
    { "default", default_theme },
    { "kilo", kilo_theme },
    { "sonokai", sonokai_theme },
    { "slate", slate_theme },
    { "evening", evening_theme },
    { "elflord", elflord_theme },
    { "murphy", murphy_theme },
    { "quiet", quiet_theme },
    { "light", light_theme }
};

int fg_color_from_config_opt(char *opt) {
    if (!strcmp(opt, "black")) return BLACK;
    else if (!strcmp(opt, "red")) return RED;
    else if (!strcmp(opt, "green")) return GREEN;
    else if (!strcmp(opt, "yellow")) return YELLOW;
    else if (!strcmp(opt, "blue")) return BLUE;
    else if (!strcmp(opt, "purple")) return PURPLE;
    else if (!strcmp(opt, "cyan")) return CYAN;
    else if (!strcmp(opt, "white")) return WHITE;
    else if (!strcmp(opt, "grey")) return GREY;
    else if (!strcmp(opt, "b_red")) return BRIGHT_RED;
    else if (!strcmp(opt, "b_green")) return BRIGHT_GREEN;
    else if (!strcmp(opt, "b_yellow")) return BRIGHT_YELLOW;
    else if (!strcmp(opt, "b_blue")) return BRIGHT_BLUE;
    else if (!strcmp(opt, "b_purple")) return BRIGHT_PURPLE;
    else if (!strcmp(opt, "b_cyan")) return BRIGHT_CYAN;

    return -1;
}

int bg_color_from_config_opt(char *opt) {
    if (!strcmp(opt, "black")) return BG_BLACK;
    else if (!strcmp(opt, "red")) return BG_RED;
    else if (!strcmp(opt, "green")) return BG_GREEN;
    else if (!strcmp(opt, "yellow")) return BG_YELLOW;
    else if (!strcmp(opt, "blue")) return BG_BLUE;
    else if (!strcmp(opt, "purple")) return BG_PURPLE;
    else if (!strcmp(opt, "cyan")) return BG_CYAN;
    else if (!strcmp(opt, "white")) return BG_WHITE;
    else if (!strcmp(opt, "grey")) return BG_GREY;
    else if (!strcmp(opt, "b_red")) return BG_BRIGHT_RED;
    else if (!strcmp(opt, "b_green")) return BG_BRIGHT_GREEN;
    else if (!strcmp(opt, "b_yellow")) return BG_BRIGHT_YELLOW;
    else if (!strcmp(opt, "b_blue")) return BG_BRIGHT_BLUE;
    else if (!strcmp(opt, "b_purple")) return BG_BRIGHT_PURPLE;
    else if (!strcmp(opt, "b_cyan")) return BG_BRIGHT_CYAN;
    else if (!strcmp(opt, "clear")) return BG_DEFAULT;

    return -1;
}

int *key_to_theme_field(char *key) {
    if (!strcmp(key, "keyword1")) return &T.hl_kw1;
    else if (!strcmp(key, "keyword2")) return &T.hl_kw2;
    else if (!strcmp(key, "comment")) return &T.hl_com;
    else if (!strcmp(key, "number")) return &T.hl_num;
    else if (!strcmp(key, "string")) return &T.hl_str;
    else if (!strcmp(key, "find")) return &T.hl_find;
    else if (!strcmp(key, "default")) return &T.hl_nil;
    else if (!strcmp(key, "linenum")) return &T.hl_lnum;
    else if (!strcmp(key, "statusbar")) return &T.hl_statbar;
    else if (!strcmp(key, "bg")) return &T.hl_bg;
    
    return NULL;
}

int evalLine(char *line) {
    char *equals = strchr(line, '=');
    if (!equals) return 0;

    *equals     = '\0'; /* Null-terminate at '=' to split key */
    char *key   = line;
    char *value = equals + 1;

    remove_spaces(key);
    remove_spaces(value);

    key[strcspn(key, "\r\n")]     = 0;
    value[strcspn(value, "\r\n")] = 0;

    if (key[0] == '\"') return 0;

    if (strcmp(key, "tab-size") == 0) {
        if (!is_number(value)) {
            handleConfigError("Not a number!");
            return 1;
        }
        E.tab_stop = atoi(value);
    } else if (strcmp(key, "show-empty-lines") == 0) {
        if (str_to_bool(value) == -1) {
            handleConfigError("Not a bool!");
            return 1;
        }
        show_empty_lines = str_to_bool(value);
    } else if (strcmp(key, "expand-tab") == 0) {
        if (str_to_bool(value) == -1) {
            handleConfigError("Not a bool!");
            return 1;
        }
        tab_expand = str_to_bool(value);
    } else if (strcmp(key, "colorscheme") == 0) {
        for (size_t i = 0; i < sizeof(theme_lookup_table) / sizeof(theme_lookup_table[0]); i++) {
            if (!strcmp(value, theme_lookup_table[i].key)) {
                setTheme(theme_lookup_table[i].value);
                return 0;
            }
        }
        handleConfigError("Invalid colorscheme!");
    } else if (strcmp(key, "autopair") == 0) {
        if (str_to_bool(value) == -1) {
            handleConfigError("Not a bool!");
            return 1;
        }
        auto_pair = str_to_bool(value);
    } else if (starts_with(key, "colr-")) {
        char *type = key + 5; // 5 is the strlen of 'colr-'

        int color = (!strcmp(type, "bg")) ? bg_color_from_config_opt(value) : fg_color_from_config_opt(value);
        
        if (key_to_theme_field(type) == NULL) {
            handleConfigError("Invalid theme field!");
            return 1;
        }

        if (color == -1) {
            handleConfigError("Invalid color!");
            return 1;
        } 

        *key_to_theme_field(type) = color;
    } else handleConfigError("Unknown config opt!");

    return 0;
}

int loadConfig() {
    char *config_file = VINE_CONF_FILE;

    FILE *file = fopen(config_file, "r");
    if (!file) {
        return 0;
    }

    char line[256];
    while (fgets(line, sizeof(line), file)) {
        evalLine(line);

        parser_at_linenum++;
    }

    fclose(file);

    return 0;
}

/* ==================== Init ==================== */

void initEditor() {
    setTheme(default_theme);

    E.cx              = 0;
    E.cy              = 0;
    E.rx              = 0;
    E.rowoff          = 0;
    E.coloff          = 0;
    E.numrows         = 0;
    E.row             = NULL;
    E.dirty           = 0;
    E.filename        = NULL;
    E.statusmsg[0]    = '\0';
    E.statusmsg_time  = 0;
    E.syntax          = NULL;
    E.linenum_padding = 4;
    E.tab_stop        = 4;

    if (getWindowSize(&E.screenrows, &E.screencols) == -1) die("getWindowSize");
    E.screenrows -= 2;
}

void handle_cont(int sig) {
    (void)sig;

    enableRawMode();
    editorOpenBuffer();

    editorSetStatusMessage("Resumed editor.");
}

int main(int argc, char *argv[]) {
    struct sigaction sa;
    sa.sa_handler = handle_cont;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;

    if (sigaction(SIGCONT, &sa, NULL) == -1) {
        die("sigaction");
        return 1;
    }

    initEditor();
    loadConfig();

    enableRawMode();
    editorOpenBuffer();

    in_editor = 1;

    if (argc >= 2) {
        editorOpen(argv[1]);
    }

    editorSetStatusMessage(
        "HELP: C-x C-s = Save | C-x C-c = Quit | C-h = Tutorial");

    while (1) {
        editorRefreshScreen();
        editorProcessKeypress();
    }

    return 0;
}
