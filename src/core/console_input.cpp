#include "core/console_input.h"

#include <QMetaObject>

#include <cerrno>
#include <cstdio>
#include <string>
#include <thread>

#ifdef Q_OS_WIN
#include <conio.h>
#include <io.h>
#else
#include <termios.h>
#include <unistd.h>
#endif

namespace akashi {

namespace {

#ifndef Q_OS_WIN
termios s_saved_termios;
bool s_termios_saved = false;
#endif

bool stdinIsTerminal()
{
#ifdef Q_OS_WIN
    return _isatty(_fileno(stdin)) != 0;
#else
    return isatty(fileno(stdin)) != 0;
#endif
}

// What the line reader reads from. On Windows, anything that as much as looks
// at a pipe waits while another thread reads from it, and Python looks at
// stdin whenever it starts - reloading the Python host would freeze the
// server. So the reader takes the real stdin along and leaves an empty one
// behind.
int takeStdin()
{
#ifdef Q_OS_WIN
    const int l_copy = _dup(_fileno(stdin));
    if (l_copy >= 0 && std::freopen("NUL", "r", stdin)) {
        return l_copy;
    }
    return _fileno(stdin);
#else
    return STDIN_FILENO;
#endif
}

// False once there is nothing more to come.
bool readByte(int f_input, char &f_byte)
{
#ifdef Q_OS_WIN
    return _read(f_input, &f_byte, 1) == 1;
#else
    ssize_t l_count = 0;
    do {
        l_count = ::read(f_input, &f_byte, 1);
    } while (l_count < 0 && errno == EINTR);
    return l_count == 1;
#endif
}

// One line without its line break; false once the input ends. Not with fgetc:
// it keeps stdin locked while it waits, and on Linux a program that ends waits
// for that lock, so the server would never finish shutting down.
bool readLine(int f_input, std::string &f_line)
{
    f_line.clear();
    char l_byte = 0;
    while (readByte(f_input, l_byte)) {
        if (l_byte == '\n') {
            return true;
        }
        f_line += l_byte;
    }
    return !f_line.empty();
}

} // namespace

ConsoleInput::ConsoleInput(QObject *parent) :
    QObject(parent),
    m_alive(std::make_shared<std::atomic_bool>(true))
{
    m_interactive = stdinIsTerminal();
}

ConsoleInput::~ConsoleInput()
{
    *m_alive = false;
#ifndef Q_OS_WIN
    if (s_termios_saved) {
        tcsetattr(STDIN_FILENO, TCSANOW, &s_saved_termios);
    }
#endif
}

void ConsoleInput::start()
{
    if (m_interactive) {
        startKeyReader();
    }
    else {
        startLineReader();
    }
}

void ConsoleInput::startLineReader()
{
    auto l_alive = m_alive;
    const int l_input = takeStdin();
    // Detached on purpose: reading blocks with no portable way to interrupt
    // it, so the thread simply runs until stdin closes or the process ends.
    std::thread([this, l_alive, l_input] {
        std::string l_line;
        while (readLine(l_input, l_line)) {
            const QString l_text = QString::fromStdString(l_line).trimmed();
            if (!*l_alive) {
                return;
            }
            QMetaObject::invokeMethod(
                this, [this, l_text] { Q_EMIT lineEntered(l_text); }, Qt::QueuedConnection);
        }
    }).detach();
}

void ConsoleInput::startKeyReader()
{
    auto l_alive = m_alive;
    auto l_emit = [this, l_alive](int f_key, QChar f_character) {
        if (!*l_alive) {
            return false;
        }
        QMetaObject::invokeMethod(
            this, [this, f_key, f_character] { Q_EMIT keyPressed(f_key, f_character); }, Qt::QueuedConnection);
        return true;
    };
    auto l_interrupt = [this, l_alive] {
        if (*l_alive) {
            QMetaObject::invokeMethod(
                this, [this] { Q_EMIT interrupted(); }, Qt::QueuedConnection);
        }
    };
    const bool l_capture = m_capture_interrupt;

#ifdef Q_OS_WIN
    std::thread([l_emit, l_interrupt, l_capture] {
        for (;;) {
            const int l_first = _getch();
            if (l_first == 0 || l_first == 0xE0) {
                switch (_getch()) {
                case 72: // up
                    if (!l_emit(KeyUp, {}))
                        return;
                    break;
                case 80: // down
                    if (!l_emit(KeyDown, {}))
                        return;
                    break;
                case 75: // left
                    if (!l_emit(KeyBack, {}))
                        return;
                    break;
                case 77: // right enters, like most terminal menus
                    if (!l_emit(KeyEnter, {}))
                        return;
                    break;
                }
            }
            else if (l_first == '\r' || l_first == '\n') {
                if (!l_emit(KeyEnter, {}))
                    return;
            }
            else if (l_first == 27) {
                if (!l_emit(KeyBack, {}))
                    return;
            }
            else if (l_first == 8) {
                if (!l_emit(KeyBackspace, {}))
                    return;
            }
            else if (l_first == 3) { // ctrl+c
                if (l_capture) {
                    l_interrupt();
                }
                return;
            }
            else if (l_first >= 32 && l_first < 127) {
                if (!l_emit(KeyCharacter, QChar(l_first)))
                    return;
            }
        }
    }).detach();
#else
    // Raw mode: keys arrive one by one, unechoed; restored on destruction.
    termios l_raw;
    if (tcgetattr(STDIN_FILENO, &s_saved_termios) == 0) {
        s_termios_saved = true;
        l_raw = s_saved_termios;
        l_raw.c_lflag &= ~(ICANON | ECHO);
        // Capturing the interrupt needs ctrl+c delivered as a byte, not a signal.
        if (m_capture_interrupt) {
            l_raw.c_lflag &= ~ISIG;
        }
        l_raw.c_cc[VMIN] = 1;
        l_raw.c_cc[VTIME] = 0;
        tcsetattr(STDIN_FILENO, TCSANOW, &l_raw);
    }

    std::thread([l_emit, l_interrupt, l_capture] {
        char l_byte = 0;
        while (read(STDIN_FILENO, &l_byte, 1) == 1) {
            if (l_byte == 3) { // ctrl+c
                if (l_capture) {
                    l_interrupt();
                }
                return;
            }
            if (l_byte == 27) {
                char l_bracket = 0, l_code = 0;
                if (read(STDIN_FILENO, &l_bracket, 1) == 1 && l_bracket == '[' && read(STDIN_FILENO, &l_code, 1) == 1) {
                    switch (l_code) {
                    case 'A':
                        if (!l_emit(KeyUp, {}))
                            return;
                        break;
                    case 'B':
                        if (!l_emit(KeyDown, {}))
                            return;
                        break;
                    case 'D':
                        if (!l_emit(KeyBack, {}))
                            return;
                        break;
                    case 'C':
                        if (!l_emit(KeyEnter, {}))
                            return;
                        break;
                    }
                }
                else {
                    if (!l_emit(KeyBack, {}))
                        return;
                }
            }
            else if (l_byte == '\r' || l_byte == '\n') {
                if (!l_emit(KeyEnter, {}))
                    return;
            }
            else if (l_byte == 127 || l_byte == 8) {
                if (!l_emit(KeyBackspace, {}))
                    return;
            }
            else if (l_byte >= 32 && l_byte < 127) {
                if (!l_emit(KeyCharacter, QChar(l_byte)))
                    return;
            }
        }
    }).detach();
#endif
}

} // namespace akashi
