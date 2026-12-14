#pragma once

#include "akashi/library_export.h"

#include <QString>
#include <QStringList>
#include <QVariant>

#include <limits>

namespace akashi {

// What a command wants to be given. Commands that describe their arguments get
// them checked before they run, and their usage, help and error messages are
// written for them:
//
//   .arguments = {Argument::number("sides").between(1, 100).defaultsTo(6)}
struct AKASHI_LIBRARY_EXPORT Argument
{
    enum class Kind
    {
        Text,
        Number,
        YesNo,
        Choice,
        Duration,
        Custom,
    };

    static Argument text(const QString &f_name) { return {f_name, Kind::Text}; }
    // Everything that is left of the line, spaces included.
    static Argument rest(const QString &f_name) { return text(f_name).toTheEnd(); }
    static Argument number(const QString &f_name) { return {f_name, Kind::Number}; }
    static Argument yesNo(const QString &f_name) { return {f_name, Kind::YesNo}; }
    static Argument choice(const QString &f_name, const QStringList &f_choices);
    // A time span like 1d12h.
    static Argument duration(const QString &f_name) { return {f_name, Kind::Duration}; }
    // A type that the program or a plugin added under this name.
    static Argument of(const QString &f_type, const QString &f_name);

    // The limits of a number, both allowed.
    Argument &between(int f_smallest, int f_largest);
    Argument &atLeast(int f_smallest) { return between(f_smallest, largest); }
    // May be left out; the command asks with has().
    Argument &orNothing();
    // May be left out, and is this then.
    Argument &defaultsTo(const QVariant &f_value);
    // Takes everything that is left of the line. Only for the last one.
    Argument &toTheEnd();
    // Takes several values with this between them, like "," for 4,7,12. The
    // command gets them as a list. With a space it also takes the rest of the
    // line.
    Argument &separatedBy(const QString &f_separator);
    // Values worth offering to somebody who types it. Others are fine too,
    // which is the difference to a choice().
    Argument &suggesting(const QStringList &f_values);
    // The same, from a list that the program or a plugin added under this name
    // with CommandRegistry::addArgumentList(). Clients are told the name, for
    // lists that they have themselves, like the songs.
    Argument &from(const QString &f_list);
    // The log shows stars in its place, and for everything behind it.
    Argument &secret();

    // What it is in words, for the help and the error messages. Only needed
    // where the type does not say enough.
    Argument &meaning(const QString &f_description);

    // How it looks in the usage line: <sides>, or [sides] when it may be left out,
    // and <sides,...> when it takes several.
    QString usage() const;

    QString name;
    Kind kind = Kind::Text;
    QString type = {};        // of a Custom one
    QStringList choices = {}; // all there are, or only suggestions when it is no Choice
    QString list = {};
    int smallest = std::numeric_limits<int>::min();
    int largest = std::numeric_limits<int>::max();
    bool can_be_left_out = false;
    bool takes_the_rest = false;
    bool is_secret = false;
    QString separator = {}; // empty when it is one value
    QVariant default_value = {};
    QString description = {};
};

} // namespace akashi
