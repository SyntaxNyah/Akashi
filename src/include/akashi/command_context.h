#pragma once

#include "akashi/action.h"
#include "akashi/command_call.h"
#include "akashi_core_export.h"

#include <QHostAddress>
#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

namespace akashi {
class Actions;
class ClientIdentity;
class Area;
class Broadcaster;
class CommandRegistry;
class CoreModerationService;
class PlayerDirectory;
class ServiceRegistry;
struct Person;
}

class ServerSettings;

namespace akashi {

// Somebody in the game. Login, punishments and address are those of the person,
// so they are the same for every character that the person plays.
class AKASHI_CORE_EXPORT TargetPlayer
{
  public:
    TargetPlayer(ClientIdentity *f_identity, const Actions *f_actions);

    int identityId() const;
    QString name() const;
    QString character() const;
    int areaId() const;
    QString ipid() const;
    bool isAuthenticated() const;
    bool canPerform(const QString &f_permission) const;

    void reply(const QString &f_message);

    bool hasSanction(const QString &f_sanction_id) const;
    void setSanction(const QString &f_sanction_id, bool f_active);

    // Returns why they could not go there. They are not told.
    Refusal changeArea(int f_area_id);
    void forceCharacterSelect();

    void sendPacket(const QString &f_header, const QStringList &f_fields);
    void closeSocket();
    QHostAddress remoteIp() const;
    QString hwid() const;
    QString characterName() const;
    bool isPmMuted() const;

    // For the server itself. It is gone when the player leaves.
    ClientIdentity &identity() const { return *m_identity; }

  private:
    ClientIdentity *m_identity;
    const Actions *m_actions;
};

// Somebody in the chat using a command.
class AKASHI_CORE_EXPORT CommandContext : public CommandCall
{
  public:
    // What it has to look up. CommandService fills it in.
    struct Parts
    {
        const PlayerDirectory *players = nullptr;
        CoreModerationService *moderation = nullptr;
        const Broadcaster *broadcaster = nullptr;
        const Actions *actions = nullptr;
        const ServerSettings *settings = nullptr;
        ServiceRegistry *services = nullptr;
        const CommandRegistry *commands = nullptr;
    };
    CommandContext(ClientIdentity &f_invoker, const Parts &f_parts, const QStringList &f_arguments,
                   const QString &f_command_name = {});

    // For the server itself. It is gone when the player leaves.
    ClientIdentity &identity() const { return *m_invoker; }

    int identityId() const;
    QString name() const;
    QString character() const;
    QString characterName() const;
    int areaId() const;
    QString areaName() const;
    // The area the invoker stands in.
    Area *area() const;
    QString ipid() const;
    QString hwid() const;
    bool isAuthenticated() const;
    bool canPerform(const QString &f_permission) const override;
    // The same question about another area - "would this resolve there?".
    bool canPerformIn(const QString &f_permission, int f_area_id) const;

    // The spec's declared escalation permission, empty when none - so a
    // body checks canPerform(escalatesTo()) and an extension clearing the
    // field opens the escalated form.
    QString escalatesTo() const;

    // True when the acted-on client holds the spec's declared immunity
    // permission - "you cannot kick another CM" - false when the spec
    // declares none or the id resolves to nobody.
    bool targetIsImmune(int f_target_id) const;

    QString aclRoleId() const;
    void setAclRoleId(const QString &f_role_id);
    QString moderatorName() const;
    void setModeratorName(const QString &f_name);
    void setAuthenticated(bool f_state);
    void setInLoginPrompt(bool f_state);

    void reply(const QString &f_message) override;
    void replyToArea(const QString &f_message);
    void replyToServer(const QString &f_message);
    void sendPacket(const QString &f_header, const QStringList &f_fields);

    // Who is meant by the ID of a player, an IPID, a hardware id, or L and a
    // number for somebody who left. f_error says why it is nobody. Players who
    // are no moderators can only use IDs: the rest tells them who is here.
    std::optional<Person> findPerson(const QString &f_text, QString &f_error) const;

    // The one online client of an argument described with
    // Argument::of("person", ...), for commands that need somebody who is
    // here. Tells the caller when they left or have several clients.
    std::optional<TargetPlayer> player(const QString &f_argument);

    // The same for what was typed at this place, for commands that do not
    // describe their arguments.
    std::optional<TargetPlayer> resolveTarget(int f_argument_index = 0);

    static int genRand(int f_min, int f_max);

    akashi::ServiceRegistry *services() const;

  private:
    std::optional<TargetPlayer> onlineClient(const Person &f_person);

    ClientIdentity *m_invoker;
    Parts m_parts;
};

} // namespace akashi
