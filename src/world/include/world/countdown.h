#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include <QDeadlineTimer>

namespace akashi {

// A timer that players see running down. Nothing happens at the end.
class Countdown
{
  public:
    bool isRunning() const { return m_is_running && !m_end.hasExpired(); }
    // What it shows now, in milliseconds.
    qint64 remaining() const { return isRunning() ? m_end.remainingTime() : m_length; }

    void set(qint64 f_milliseconds) { *this = {}, m_length = f_milliseconds; }
    // After a pause it goes on from there, otherwise it starts over.
    void start()
    {
        m_end.setRemainingTime(m_length);
        m_is_running = true;
    }
    void pause()
    {
        m_length = remaining();
        m_is_running = false;
    }

  private:
    qint64 m_length = 0;
    QDeadlineTimer m_end;
    bool m_is_running = false;
};

} // namespace akashi
