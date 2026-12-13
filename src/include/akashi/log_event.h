#pragma once

#include "akashi/log_entry.h"

#include <QString>

namespace akashi {

namespace log_type {
inline const QString IC = QStringLiteral("ic");
inline const QString OOC = QStringLiteral("ooc");
inline const QString Music = QStringLiteral("music");
inline const QString Login = QStringLiteral("login");
inline const QString CMD = QStringLiteral("cmd");
inline const QString Kick = QStringLiteral("kick");
inline const QString Ban = QStringLiteral("ban");
inline const QString Modcall = QStringLiteral("modcall");
inline const QString Connect = QStringLiteral("connect");
} // namespace log_type

// What the server writes to its log. The log itself keeps every event as a
// LogEntry, with each of these values under its name here.
struct LogEvent
{
    qint64 timestamp = 0;
    QString type;
    QString area;
    QString char_name;
    QString ooc_name;
    QString ipid;
    QString client_id;
    QString message;
    QString args;
    QString moderator;
    QString target_ipid;
    QString duration;
    QString hwid;
    bool success = true;

    operator LogEntry() const
    {
        return {timestamp, type, area.isEmpty() ? QStringLiteral("SERVER") : area, {{QStringLiteral("area"), area}, {QStringLiteral("char_name"), char_name}, {QStringLiteral("ooc_name"), ooc_name}, {QStringLiteral("ipid"), ipid}, {QStringLiteral("client_id"), client_id}, {QStringLiteral("message"), message}, {QStringLiteral("args"), args}, {QStringLiteral("moderator"), moderator}, {QStringLiteral("target_ipid"), target_ipid}, {QStringLiteral("duration"), duration}, {QStringLiteral("hwid"), hwid}, {QStringLiteral("success"), success ? QStringLiteral("SUCCESS") : QStringLiteral("FAILED")}}};
    }

    static LogEvent fromEntry(const LogEntry &f_entry)
    {
        const auto l_value = [&f_entry](const QString &f_name) { return f_entry.values.value(f_name); };
        return {.timestamp = f_entry.timestamp,
                .type = f_entry.type,
                .area = l_value(QStringLiteral("area")),
                .char_name = l_value(QStringLiteral("char_name")),
                .ooc_name = l_value(QStringLiteral("ooc_name")),
                .ipid = l_value(QStringLiteral("ipid")),
                .client_id = l_value(QStringLiteral("client_id")),
                .message = l_value(QStringLiteral("message")),
                .args = l_value(QStringLiteral("args")),
                .moderator = l_value(QStringLiteral("moderator")),
                .target_ipid = l_value(QStringLiteral("target_ipid")),
                .duration = l_value(QStringLiteral("duration")),
                .hwid = l_value(QStringLiteral("hwid")),
                .success = l_value(QStringLiteral("success")) != QStringLiteral("FAILED")};
    }
};

} // namespace akashi
