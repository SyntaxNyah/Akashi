#pragma once

// The packets of the judge, and of the timers.
// Each can be read and written, so a server and a client share them. A packet
// that is too short reads as nothing.

#include "protocol/export.h"
#include "protocol/packet.h"

#include <QString>
#include <QStringList>

#include <optional>

namespace ao2 {

enum TimerAction
{
    TIMER_START = 0,
    TIMER_PAUSE = 1,
    TIMER_SHOW = 2,
    TIMER_HIDE = 3,
};

// RT: the judge shows a large text, like "Witness Testimony".
struct PROTOCOL_EXPORT SplashToServer
{
    QString splash;
    std::optional<QString> variant = std::nullopt; // which verdict

    static std::optional<SplashToServer> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// RT: a large text appears.
struct PROTOCOL_EXPORT SplashToClient
{
    QString splash;
    std::optional<QString> variant = std::nullopt; // which verdict

    static std::optional<SplashToClient> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// HP: the judge sets a penalty bar.
struct PROTOCOL_EXPORT PenaltyToServer
{
    int bar = 0; // 1 defence, 2 prosecution
    int value = 0;

    static std::optional<PenaltyToServer> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// HP: a penalty bar has a new value.
struct PROTOCOL_EXPORT PenaltyToClient
{
    int bar = 0; // 1 defence, 2 prosecution
    int value = 0;

    static std::optional<PenaltyToClient> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// TI: something happens to one of the timers.
struct PROTOCOL_EXPORT TimerToClient
{
    int timer = 0;
    int action = 0;                                 // one of TimerAction
    std::optional<int> milliseconds = std::nullopt; // for starting and pausing

    static std::optional<TimerToClient> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

} // namespace ao2
