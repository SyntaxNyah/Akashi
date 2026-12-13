#include "packets/area_music.h"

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

        f_context.pickSong(l_music->entry, l_music->effects.value_or(0));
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

        f_context.showSplash(l_splash->splash, l_splash->variant.value_or(QString()));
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

        f_context.addEvidence(l_evidence->evidence);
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

        f_context.changePenalty(l_penalty->bar, l_penalty->value);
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
