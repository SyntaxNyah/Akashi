#include "core/backgrounds.h"

#include "akashi/area_rule.h"
#include "core/client_session.h"
#include "core/music/music.h"
#include "core/server_context.h"
#include "protocol/ao2/chat.h"
#include "protocol/ao2/names.h"
#include "settings/config_store.h"
#include "world/area.h"

namespace akashi {

static const ActionKind CHANGE_BACKGROUND{.name = QStringLiteral("change_background"), .rule = AreaEvents::BackgroundChanged};

static Refusal mayChangeBackground(const ClientSession &f_client)
{
    return f_client.canActInArea() ? std::nullopt : Refusal("Spectators are blocked from changing the background.");
}

Backgrounds::Backgrounds(ServerContext &f_server) :
    m_server(f_server)
{
    m_server.actions()->add<Background>(CHANGE_BACKGROUND, std::bind_front(&Backgrounds::change, this));
}

Outcome Backgrounds::change(const Actor &f_actor, int f_area_id, Background f_new)
{
    QString l_side;
    const auto l_change = [&](Action &f_action) -> Refusal {
        Area &l_area = f_action.area();
        if (!l_area.ignoreBgList() && !m_server.backgrounds().contains(f_new.background, Qt::CaseInsensitive)) {
            return "Invalid background name.";
        }
        l_area.setBackground(f_new.background);
        l_side = l_area.side();

        // It brings its own ambience. None means silence.
        const QString l_ambience = m_server.configStore()->settings("ambience")->value(f_new.background + "/ambience").toString();
        const Sound l_sound{l_ambience.isEmpty() ? QString(ao2::STOP_MUSIC) : l_ambience, music::Source::Background};
        f_action.answer(m_server.music()->playAmbience(f_actor, f_area_id, l_sound).text);
        return std::nullopt;
    };
    const auto l_packets = [&](const Background &f_seen) -> QList<Packet> {
        const QString l_by = f_actor.isPlayer() ? f_actor.character : f_actor.showname;
        const QString l_notice = l_by + " changed the background to " + f_seen.background;
        return {ao2::BackgroundToClient{.background = f_seen.background, .position = l_side}.write(),
                ao2::ChatToClient{.name = m_server.serverNickname(), .message = l_notice, .from_server = true}.write()};
    };
    return m_server.actions()->run(CHANGE_BACKGROUND, f_actor, f_area_id, f_new, mayChangeBackground, l_change, l_packets);
}

} // namespace akashi
