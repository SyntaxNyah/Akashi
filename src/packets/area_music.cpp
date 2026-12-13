#include "packets/area_music.h"

#include "akashi/area_rule.h"
#include "akashi/permissions.h"
#include "packets/packet_registry.h"
#include "protocol/ao2/evidence.h"
#include "protocol/ao2/judge.h"
#include "protocol/ao2/music.h"
#include "protocol/ao2/names.h"

namespace akashi {

namespace {

class MusicChangeHandler : public PacketHandler
{
  public:
    void handle(const Packet &f_packet, PacketContext &f_context) const override
    {
        const auto l_music = ao2::MusicToServer::read(f_packet);
        if (!l_music) {
            return;
        }

        // The packet historically does two jobs: an argument that is no
        // song moves the client to the area of that name instead.
        if (!f_context.hasSong(l_music->entry) && l_music->entry != ao2::STOP_MUSIC) {
            const int l_local = f_context.floorAreaNames().indexOf(l_music->entry);
            if (l_local >= 0) {
                int l_global = f_context.floorAreaToGlobal(l_local);
                if (l_global >= 0)
                    f_context.changeArea(l_global);
            }
            return;
        }

        if (f_context.isSpectator() || !f_context.canActInArea()) {
            f_context.sendServerMessage("Spectators are blocked from changing the music.");
            return;
        }
        if (f_context.isDjBlocked()) {
            f_context.sendServerMessage("You are blocked from changing the music.");
            return;
        }

        // The verb owns everything from the rules on: jukebox interception,
        // alias resolution, the mutation, the broadcast and the music log.
        const auto l_refusal = f_context.playMusic(l_music->entry, MusicSource::List, l_music->character, l_music->effects.value_or(0));
        if (l_refusal) {
            f_context.sendServerMessage(*l_refusal);
        }
    }
};

class JudgeSplashHandler : public PacketHandler
{
  public:
    void handle(const Packet &f_packet, PacketContext &f_context) const override
    {
        const auto l_splash = ao2::SplashToServer::read(f_packet);
        if (!l_splash) {
            return;
        }

        if (f_context.isSpectator() || !f_context.canActInArea()) {
            f_context.sendServerMessage("Spectators are blocked from using the judge controls.");
            return;
        }
        if (f_context.isWtceBlocked()) {
            f_context.sendServerMessage("You are blocked from using the judge controls.");
            return;
        }
        // Still cooling down; dropped silently.
        if (!f_context.startWtceCooldown()) {
            return;
        }

        // The verb owns the wtce_used rules, the broadcast and the log.
        const auto l_refusal = f_context.useWtce(l_splash->splash, l_splash->variant);
        if (l_refusal) {
            f_context.sendServerMessage(*l_refusal);
        }
    }
};

class EvidenceAddHandler : public PacketHandler
{
  public:
    void handle(const Packet &f_packet, PacketContext &f_context) const override
    {
        const auto l_evidence = ao2::EvidenceAddToServer::read(f_packet);
        if (!l_evidence) {
            return;
        }

        // Evidence access is enforced by the check_evidence_access floor rule.
        auto l_rule_block = f_context.checkBeforeRule(AreaEvents::EvidenceAdded, {{QStringLiteral("name"), l_evidence->evidence.name}});
        if (l_rule_block) {
            f_context.sendServerMessage(*l_rule_block);
            return;
        }

        // The hidden-CM owner tagging happens inside the evidence path.
        f_context.addEvidence(l_evidence->evidence.name, l_evidence->evidence.description, l_evidence->evidence.image);
        f_context.runAfterRule(AreaEvents::EvidenceAdded, {{QStringLiteral("name"), l_evidence->evidence.name}});
    }
};

class PenaltyHandler : public PacketHandler
{
  public:
    void handle(const Packet &f_packet, PacketContext &f_context) const override
    {
        const auto l_penalty = ao2::PenaltyToServer::read(f_packet);
        if (!l_penalty) {
            return;
        }

        if (f_context.isSpectator() || !f_context.canActInArea()) {
            f_context.sendServerMessage("Spectators are blocked from using the judge controls.");
            return;
        }
        if (f_context.isWtceBlocked()) {
            f_context.sendServerMessage("You are blocked from using the judge controls.");
            return;
        }

        // The verb owns the wtce_used rules, the mutation, both HP
        // broadcasts and the log.
        const auto l_refusal = f_context.changePenalty(l_penalty->bar, l_penalty->value);
        if (l_refusal) {
            f_context.sendServerMessage(*l_refusal);
        }
    }
};

} // namespace

void registerAreaMusicPackets(PacketRegistry &f_handlers)
{
    const QString l_owner = QStringLiteral("core");

    f_handlers.registerHandler({ao2::HEADER_MC, permission::user}, std::make_shared<MusicChangeHandler>(), l_owner);
    f_handlers.registerHandler({ao2::HEADER_RT, permission::user}, std::make_shared<JudgeSplashHandler>(), l_owner);
    f_handlers.registerHandler({ao2::HEADER_PE, permission::user}, std::make_shared<EvidenceAddHandler>(), l_owner);
    f_handlers.registerHandler({ao2::HEADER_HP, permission::user}, std::make_shared<PenaltyHandler>(), l_owner);
}

} // namespace akashi
