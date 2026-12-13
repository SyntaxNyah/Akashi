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
class ClientIdentity;
class ClientSession;
}
class ServerContext;

namespace akashi {
class Area;
class ServiceRegistry;
struct ServerParts;
}

namespace akashi {

// Somebody in the game. Login, punishments and address are those of the person,
// so they are the same for every character that the person plays.
class AKASHI_CORE_EXPORT TargetPlayer
{
  public:
    explicit TargetPlayer(ClientIdentity *f_identity);
    // The identity that the packets of the client are about.
    explicit TargetPlayer(ClientSession *f_client);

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
};

// Somebody in the chat using a command.
class AKASHI_CORE_EXPORT CommandContext : public CommandCall
{
  public:
    CommandContext(ClientIdentity *f_invoker, ServerContext *f_server, const QStringList &f_arguments,
                   const QString &f_command_name = {});
    CommandContext(ClientSession *f_invoker, ServerContext *f_server, const QStringList &f_arguments,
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

    // The player of an argument described with Argument::of("player", ...).
    std::optional<TargetPlayer> player(const QString &f_argument) const;

    // The player whose ID was typed at this place, for commands that do not
    // describe their arguments. Tells the caller when there is none.
    std::optional<TargetPlayer> resolveTarget(int f_argument_index = 0);

    static int genRand(int f_min, int f_max);

    akashi::ServiceRegistry *services() const;
    // The parts of the server, like the players and the world.
    const ServerParts &parts() const;
    // Only for what concerns the whole server, like reloading its files.
    ServerContext *server() const;

  private:
    ClientIdentity *m_invoker;
    ServerContext *m_server;
};

} // namespace akashi
