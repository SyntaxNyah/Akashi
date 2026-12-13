#pragma once

#include "akashi_core_export.h"
#include "core/actions.h"

#include <QObject>
#include <QString>

class ServerSettings;

namespace akashi {

struct AKASHI_CORE_EXPORT TestimonyChange
{
    Q_GADGET
    Q_PROPERTY(akashi::TestimonyRecorder::State state MEMBER state)

  public:
    TestimonyRecorder::State state = TestimonyRecorder::State::Stopped;
};

struct AKASHI_CORE_EXPORT StatementRemoval
{
    Q_GADGET
    Q_PROPERTY(int statement MEMBER statement)

  public:
    int statement = 0; // 1 is the first one after the title
};

struct AKASHI_CORE_EXPORT TestimonyFile
{
    Q_GADGET
    Q_PROPERTY(QString name MEMBER name)

  public:
    QString name;
};

// Recording a testimony and playing it back. The statements themselves come
// from what is said in character, see IcChatActions.
class AKASHI_CORE_EXPORT TestimonyActions
{
  public:
    TestimonyActions(Actions &f_actions, const ServerSettings &f_settings);

    // Recording starts a new testimony, Playback starts it from the title.
    Outcome changeState(const Actor &f_actor, int f_area_id, TestimonyChange f_change);
    Outcome removeStatement(const Actor &f_actor, int f_area_id, StatementRemoval f_removal);
    // Replaces the testimony of the area with a saved one.
    Outcome load(const Actor &f_actor, int f_area_id, TestimonyFile f_file);
    // Not an action, because it changes nothing in the area.
    static Outcome save(Area &f_area, const QString &f_name);

  private:
    Actions &m_actions;
    const ServerSettings &m_settings;
};

} // namespace akashi
