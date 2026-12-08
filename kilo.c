/*** includes  ***/
#include <stdio.h>
#include <unistd.h>
#include <termios.h>
#include <stdlib.h>
#include <ctype.h>
#include <stdbool.h>
#include <errno.h>
#include <sys/ioctl.h>
#include <string.h>

#define CNTRL_KEY(k) ((k) & (0x1f))

/*** data ***/
struct editorConfig
{
    // cx represent rows for me and cy represent columns for me.
    int cx, cy;
    struct termios original_terminal_state;
    size_t rows;
    size_t cols;
};

struct editorConfig E;

struct abuf
{
    char *buffer;
    int len;
};

/*** enums ***/
enum editorKey
{
    ARROW_UP = 1000,
    ARROW_DOWN,
    ARROW_RIGHT,
    ARROW_LEFT,
    PAGE_UP,  // fn + arrow up
    PAGE_DOWN // fn + arrow down
};

#define ABUF_INIT {NULL, 0}

void abAppend(struct abuf *ab, char *bufToWrite, int bufLength)
{

    char *new = realloc(ab->buffer, ab->len + bufLength);
    if (new == NULL)
        return;
    memcpy(&new[ab->len], bufToWrite, bufLength);
    ab->buffer = new;
    ab->len += bufLength;
}

void abFree(struct abuf *ab)
{
    free(ab->buffer);
}

/*** terminal ***/
void die(const char *s)
{
    // clear the screen
    write(STDOUT_FILENO, "\x1b[2J", 4);
    // bring the cursor back to the first row and first column
    write(STDOUT_FILENO, "\x1b[H", 3);
    perror(s);
    exit(1);
}

void disableRawMode(void)
{
    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &E.original_terminal_state) == -1)
        die("tcsetattr");
}

// function to enable the raw mode of terminal, because it normally runs in canonical mode, which reads
// the input only when the enter button is pressed.
void enableRawMode(void)
{
    if (tcgetattr(STDIN_FILENO, &E.original_terminal_state) == -1)
        die("tcgetattr");
    // this disableRawMode function will be called when the program ends;
    atexit(disableRawMode);
    struct termios rawModeTermios = E.original_terminal_state;
    rawModeTermios.c_lflag &= ~(ECHO | ICANON | IEXTEN | ISIG);
    rawModeTermios.c_cflag |= (CS8);
    rawModeTermios.c_iflag &= ~(BRKINT | IXON | ICRNL | INPCK | ISTRIP);
    rawModeTermios.c_oflag &= ~(OPOST);
    // rawModeTermios.c_cc[VMIN] = 0;
    // rawModeTermios.c_cc[VTIME] = 1;
    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &rawModeTermios) == -1)
        die("tcsetattr");
}

// method to print the 1 byte number in binary format;
void printNumberInBinary(u_int8_t number)
{
    char *bits = malloc(sizeof(char) * sizeof(number));
    if (bits == NULL)
        return;
    for (size_t i = 0; i < sizeof(number) * 10; i++)
    {
        if ((number & (1 << i)) != 0)
        {
            *(bits + i) = '1';
        }
        else
        {
            *(bits + i) = '0';
        }
    }

    printf("%s\n", bits);
    free(bits);
}

void checkInvert(void)
{
    u_int8_t sachin = 8;
    printNumberInBinary(sachin);
    printNumberInBinary(~sachin);
}

int editorReadKey(void)
{
    int bytesRead;
    char c = '\0';
    bytesRead = read(STDIN_FILENO, &c, 1);
    if (bytesRead != 1)
    {
        if (bytesRead == -1 && errno != EAGAIN)
        {
            die("read");
        }
    }

    // handling the escape sequences.
    if (c == '\x1b')
    {
        char seq[3];
        if (read(STDIN_FILENO, &seq[0], 1) != 1)
            return '\x1b';
        if (read(STDIN_FILENO, &seq[1], 1) != 1)
            return '\x1b';
        if (seq[0] == '[')
        {
            if (seq[1] >= '0' && seq[1] <= '9')
            {
                if(read(STDIN_FILENO, &seq[2],1) != 1)return '\x1b';
                if(seq[2] == '~'){
                    switch(seq[1]){
                        case '5' : return PAGE_UP;
                        case '6' : return PAGE_DOWN;
                    }
                }
            }
            else
            {
                switch (seq[1])
                {
                case 'A':
                    return ARROW_UP;
                case 'B':
                    return ARROW_DOWN;
                case 'C':
                    return ARROW_RIGHT;
                case 'D':
                    return ARROW_LEFT;
                }
            }
        }
        return '\x1b';
    }
    return c;
}

/*** output ***/
void editorDrawRows(struct abuf *ab)
{
    for (size_t i = 0; i < E.rows; i++)
    {

        if (i == E.rows / 6)
        {
            char bytesToWrite[100];
            int numberOfBytesWritten = snprintf(bytesToWrite, sizeof(bytesToWrite), "Welcome to %s editor", "Sachin's");
            if (numberOfBytesWritten > E.cols)
            {
                numberOfBytesWritten = E.cols;
            }
            int padding = (E.cols - numberOfBytesWritten) / 2;
            if (padding)
            {
                abAppend(ab, "~", 1);
                padding--;
            }
            while (padding)
            {
                abAppend(ab, " ", 1);
                padding--;
            }
            abAppend(ab, bytesToWrite, numberOfBytesWritten);
        }
        else
        {
            // if the row is the last row of the terminal then only print(~) for the row.
            abAppend(ab, "~", 1);
        }

        abAppend(ab, "\x1b[K", 3);
        if (i != E.rows - 1)
        {
            abAppend(ab, "\r\n", 3);
        }
    }
}

void editorRefreshScreen(void)
{

    struct abuf ab = ABUF_INIT;
    // this escape sequence is to disable the cursor(so that we don't see flicker issue when refreshing the screen) -> https://vt100.net/docs/vt100-ug/chapter3.html#RM
    // https://vt100.net/docs/vt510-rm/DECTCEM.html
    abAppend(&ab, "\x1b[?25l", 6);
    // clear the screen
    editorDrawRows(&ab);

    // bring the cursor back to first row and first column
    char buf[32];
    int numberOfBytesWritten = snprintf(buf, sizeof(buf), "\x1b[%d;%dH", E.cx + 1, E.cy + 1);
    abAppend(&ab, buf, numberOfBytesWritten);

    // this escape sequence is to enable the cursor back again -> https://vt100.net/docs/vt100-ug/chapter3.html#SM
    // https://vt100.net/docs/vt510-rm/DECTCEM.html
    abAppend(&ab, "\x1b[?25h", 6);
    write(STDOUT_FILENO, ab.buffer, ab.len);
    abFree(&ab);
}

/*** input ***/
void editorMoveCursor(int key){
    switch(key){
        case ARROW_UP:
            if (E.cx > 1)
                E.cx--;
            break;
        case ARROW_DOWN:
            if (E.cx < E.rows)
                E.cx++;
            break;
        case ARROW_RIGHT:
            if (E.cy < E.cols)
                E.cy++;
            break;
        case ARROW_LEFT:
            if (E.cy > 1)
                E.cy--;
            break;
    }
}


void editorProcessKeypress(void)
{
    int c = editorReadKey();
    switch (c)
    {
    case CNTRL_KEY('k'):
        // This escape sequence is used to erase all the data from the screen.
        // documentation for this escape sequence -> https://vt100.net/docs/vt100-ug/chapter3.html#ED
        write(STDOUT_FILENO, "\x1b[2J", 4);
        // This escape sequence is used to change the position of the cursor
        // documentation for this escape sequence -> https://vt100.net/docs/vt100-ug/chapter3.html#CUP
        write(STDOUT_FILENO, "\x1b[H", 3);

        // reset the fn + up/down (https://www.google.com/search?gs_lcrp=EgZjaHJvbWUyBggAEEUYOTIICAEQABgWGB4yCAgCEAAYFhgeMggIAxAAGBYYHjIICAQQABgWGB4yCAgFEAAYFhgeMggIBhAAGBYYHjIICAcQABgWGB4yCAgIEAAYFhgeMggICRAAGBYYHtIBBzM4NGowajeoAgCwAgA&sourceid=chrome&ie=UTF-8&atvm=1&sxsrf=AKL5yDg4daIDamasSiDS1al7yIJwH7AFDA%3A1796747651199&ved=0CAEQ2_wOahgKEwig_aT1u8SYAxUAAAAAHQAAAAAQgwI&mstk=AUtExfA0ifDp6_lQqSA_ZbTWUjjIrcog_QCelCB_UBA5U73Ndo1spDY4WM8kRB_fxI6i2KRFvcTxO5W1-GYZnAM2Fzri56vnUvNAIhI5vlILoigYYQXs472Y3n8EK0BY_BANh7lvhj3wLSNeCU2_DhtXOH70Lmhdnfyk_34&mtid=DWIYa8LaMciYseMP7MaUoQk&csuir=1&aep=26&q=C+%E0%A4%B2%E0%A5%88%E0%A4%82%E0%A4%97%E0%A5%8D%E0%A4%B5%E0%A5%87%E0%A4%9C+%E0%A4%AE%E0%A5%87%E0%A4%82+%27%5C%5Cx1b%27+%E0%A4%95%E0%A5%8D%E0%A4%AF%E0%A4%BE+%E0%A4%B9%E0%A5%88+%E0%A4%94%E0%A4%B0+%E0%A4%AF%E0%A4%B9+%E0%A4%95%E0%A5%8D%E0%A4%AF%E0%A4%BE+%E0%A4%B0%E0%A4%BF%E0%A4%AA%E0%A5%8D%E0%A4%B0%E0%A5%87%E0%A4%9C%E0%A4%BC%E0%A5%87%E0%A4%82%E0%A4%9F+%E0%A4%95%E0%A4%B0%E0%A4%A4%E0%A4%BE+%E0%A4%B9%E0%A5%88%3F&udm=50)
        write(STDOUT_FILENO, "\x1b[?1049l",8);
        exit(0);
        break;
    case ARROW_UP:
    case ARROW_DOWN:
    case ARROW_RIGHT:
    case ARROW_LEFT:
        editorMoveCursor(c);
        break;
    case PAGE_UP:
        E.cx = 0;
        break;
    case PAGE_DOWN:
        E.cx = E.rows;
        break;
    default:
        printf("%d\r\n", c);
    }
}

// get cursor position through device status report escape sequence.
int getCursorPositionThroughDeviceStatusReport(size_t *rows, size_t *cols)
{
    // this write helps us to print the current position of the cursor, documentation for this -> https://vt100.net/docs/vt100-ug/chapter3.html#DSR
    if (write(STDOUT_FILENO, "\x1b[6n", 4) != 4)
        return -1;

    char c;
    char *rowsAsString = malloc(sizeof(char) * 5);
    char *colsAsString = malloc(sizeof(char) * 5);
    size_t rowStringIdx = 0;
    size_t colStringIdx = 0;
    bool rowStart = false;
    bool colStart = false;
    while (read(STDIN_FILENO, &c, 1) == 1)
    {
        if (rowStart && !colStart && (c - '0') >= 0 && (c - '0') <= 9)
        {
            *(rowsAsString + rowStringIdx) = c;
            rowStringIdx++;
        }
        else if (colStart && (c - '0') >= 0 && (c - '0') <= 9)
        {
            *(colsAsString + colStringIdx) = c;
            colStringIdx++;
        }
        if (c == '[')
        {
            rowStart = true;
        }
        else if (c == ';')
        {
            *(rowsAsString + rowStringIdx) = '\0';
            colStart = true;
        }
        if (c == 'R')
        {
            *(colsAsString + colStringIdx) = '\0';
            break;
        }
    }
    *rows = atoi(rowsAsString);
    *cols = atoi(colsAsString);
    free(rowsAsString);
    free(colsAsString);
    return 0;
}

// method to fetch the
int getTerminalSize(size_t *rows, size_t *cols)
{
    struct winsize ws;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == -1 || ws.ws_col == 0)
    {
        if (write(STDOUT_FILENO, "\x1b[999C\x1b[999B", 12) != 12)
        { // if twelve bytes are not written then we know some error happened.
            return -1;
        }
        return getCursorPositionThroughDeviceStatusReport(rows, cols);
    }
    else
    {
        *cols = ws.ws_col;
        *rows = ws.ws_row;
    }
    return 0;
}

void initEditor(void)
{
    E.cx = 0;
    E.cy = 0;

    // printing this escape sequence makes it possible to allow fn + up/down to be registered in the program instead of terminal scrolling.
    write(STDOUT_FILENO, "\x1b[?1049h",8);
    int terminalSize = getTerminalSize(&E.rows, &E.cols);
    if (terminalSize != 0)
    {
        die("GetWindowSize failed");
    }
}

/*** init ***/
int main(void)
{
    enableRawMode();
    initEditor();

    while (true)
    {
        editorRefreshScreen();
        editorProcessKeypress();
    }
    return 0;
}
