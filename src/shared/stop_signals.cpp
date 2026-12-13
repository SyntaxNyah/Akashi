#include "shared/stop_signals.h"

#include <QCoreApplication>

#ifdef Q_OS_WIN
#include <qt_windows.h>

#include <atomic>
#else
#include <QSocketNotifier>

#include <csignal>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace akashi {

// Queued, so that a request that comes before the event loop runs is not lost.
static void quitApplication()
{
    QMetaObject::invokeMethod(QCoreApplication::instance(), &QCoreApplication::quit, Qt::QueuedConnection);
}

#ifdef Q_OS_WIN

static std::atomic_bool s_asked = false;

// Windows calls this on a thread of its own.
static BOOL WINAPI onConsoleEvent(DWORD f_event)
{
    if (s_asked.exchange(true)) {
        return FALSE;
    }
    quitApplication();
    if (f_event != CTRL_C_EVENT && f_event != CTRL_BREAK_EVENT) {
        // The window closes or the user logs off: the program is ended as soon
        // as this returns, so it waits until the program has ended by itself.
        Sleep(INFINITE);
    }
    return TRUE;
}

void quitOnStopSignals()
{
    SetConsoleCtrlHandler(&onConsoleEvent, TRUE);
}

#else

static int s_signal_sockets[2] = {-1, -1};

// Hardly anything may be called in here, so it only leaves a note.
static void onSignal(int)
{
    const char l_byte = 1;
    [[maybe_unused]] const ssize_t l_written = ::write(s_signal_sockets[0], &l_byte, 1);
}

void quitOnStopSignals()
{
    if (::socketpair(AF_UNIX, SOCK_STREAM, 0, s_signal_sockets) != 0) {
        return;
    }
    auto *l_notifier = new QSocketNotifier(s_signal_sockets[1], QSocketNotifier::Read, QCoreApplication::instance());
    QObject::connect(l_notifier, &QSocketNotifier::activated, l_notifier, [l_notifier] {
        l_notifier->setEnabled(false);
        quitApplication();
    });
    struct sigaction l_action = {};
    l_action.sa_handler = &onSignal;
    sigemptyset(&l_action.sa_mask);
    // The second time, the signal does what it does without us.
    l_action.sa_flags = SA_RESTART | SA_RESETHAND;
    for (const int l_signal : {SIGINT, SIGTERM, SIGHUP}) {
        struct sigaction l_before = {};
        // "nohup" asks for a closed terminal to be ignored.
        if (::sigaction(l_signal, nullptr, &l_before) == 0 && l_before.sa_handler != SIG_IGN) {
            ::sigaction(l_signal, &l_action, nullptr);
        }
    }
}

#endif

} // namespace akashi
