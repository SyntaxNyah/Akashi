#include "core/actions/background_actions.h"

#include "akashi/area_rule.h"
#include "core/actions/music_actions.h"
#include "core/actions/ooc_chat_actions.h"
#include "core/client_identity.h"
#include "protocol/ao2/chat.h"
#include "protocol/ao2/names.h"
#include "settings/config_store.h"
#include "world/area.h"

namespace akashi {

// These are functions because the names of the events are not there yet when
// the variables of a file are set up.
static const ActionKind &changeBackgroundKind()
{
    static const ActionKind s_kind{.name = QStringLiteral("change_background"), .rule = AreaEvents::BackgroundChanged};
    return s_kind;
}
static const ActionKind &changeSideKind()
{
    static const ActionKind s_kind{.name = QStringLiteral("change_background_side"), .rule = AreaEvents::BackgroundChanged};
    return s_kind;
}

static Refusal mayChangeBackground(const ClientIdentity &f_identity)
{
    return f_identity.canActInArea() ? std::nullopt : Refusal("Spectators are blocked from changing the background.");
}

BackgroundActions::BackgroundActions(Actions &f_actions, MusicActions &f_music, ConfigStore &f_config, const ServerSettings &f_settings) :
    m_actions(f_actions),
    m_music_actions(f_music),
    m_config(f_config),
    m_settings(f_settings)
{
    m_actions.add<Background>(changeBackgroundKind(), std::bind_front(&BackgroundActions::change, this));
    m_actions.add<BackgroundSide>(changeSideKind(), std::bind_front(&BackgroundActions::changeSide, this));
}

Outcome BackgroundActions::change(const Actor &f_actor, int f_area_id, Background f_new)
{
    QString l_side;
    const auto l_change = [&](Action &f_action) -> Refusal {
        Area &l_area = f_action.area();
        if (!l_area.ignoreBgList() && !m_names.contains(f_new.background, Qt::CaseInsensitive)) {
            return "Invalid background name.";
        }
        l_area.setBackground(f_new.background);
        l_side = l_area.side();

        // It brings its own ambience. None means silence.
        const QString l_ambience = m_config.settings("ambience")->value(f_new.background + "/ambience").toString();
        const Sound l_sound{l_ambience.isEmpty() ? QString(ao2::STOP_MUSIC) : l_ambience, music::Source::Background};
        f_action.answer(m_music_actions.playAmbience(f_actor, f_area_id, l_sound).text);
        return std::nullopt;
    };
    const auto l_packets = [&](const Background &f_seen, const ClientIdentity &) -> QList<Packet> {
        return {ao2::BackgroundToClient{.background = f_seen.background, .position = l_side}.write(),
                serverMessage(m_settings, f_actor.characterOrName() + " changed the background to " + f_seen.background)};
    };
    return m_actions.run(changeBackgroundKind(), f_actor, f_area_id, f_new, mayChangeBackground, l_change, l_packets);
}

Outcome BackgroundActions::changeSide(const Actor &f_actor, int f_area_id, BackgroundSide f_new)
{
    QString l_background;
    const auto l_change = [&](Action &f_action) -> Refusal {
        f_action.area().setSide(f_new.side);
        l_background = f_action.area().background();
        return std::nullopt;
    };
    const auto l_packets = [&](const BackgroundSide &f_seen, const ClientIdentity &) -> QList<Packet> {
        const QString l_what = f_seen.side.isEmpty() ? QStringLiteral(" unlocked the background side") : " locked the background side to " + f_seen.side;
        return {ao2::BackgroundToClient{.background = l_background, .position = f_seen.side}.write(), serverMessage(m_settings, f_actor.characterOrName() + l_what)};
    };
    // Only CMs get the command for it.
    return m_actions.run(changeSideKind(), f_actor, f_area_id, f_new, noPermissionNeeded, l_change, l_packets);
}

} // namespace akashi
