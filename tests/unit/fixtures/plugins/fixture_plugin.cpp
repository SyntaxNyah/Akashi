// AI-generated: written by Claude.
// One source, built several times by the test CMake file with a different
// manifest and behaviour each, so the plugin manager tests can swap one
// real library for another.
#include "akashi/config_store.h"
#include "akashi/plugin.h"
#include "akashi/service_registry.h"
#include "core/command_context.h"
#include "core/command_registry.h"
#include "core/command_spec.h"
#include "proto/packet_service.h"

#include <QMetaType>

// Something of the plugin's own that core could be left holding.
struct FixtureType
{
    int value = 0;
};

class FixtureHandler : public akashi::PacketHandler
{
  public:
    void handle(const akashi::Message &, akashi::IPacketContext &) const override {}
};

class FixtureService : public akashi::IService
{
  public:
    QString serviceId() const override { return QStringLiteral("test.service"); }
    akashi::ServiceVersion serviceVersion() const override { return {1, 0, 0}; }
};

class FixturePlugin : public QObject, public akashi::IPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID AkashiPlugin_iid FILE "fixture_plugin.json")
    Q_INTERFACES(akashi::IPlugin)

  public:
    QString id() const override { return QStringLiteral(FIXTURE_ID); }
    akashi::ServiceVersion pluginVersion() const override { return {1, 0, 0}; }

    bool load(akashi::ServiceRegistry &services) override
    {
        // The description comes from the compiled code, not the manifest,
        // so a test can tell which build is really running. The counter
        // only ever reads 1 when every start gets fresh static variables.
        static int s_starts = 0;
        akashi::CommandSpec l_spec;
        l_spec.name = QStringLiteral(FIXTURE_ID);
        l_spec.gate = {QStringLiteral("none")};
        l_spec.description = QStringLiteral(FIXTURE_CODE) + QStringLiteral(" start %1").arg(++s_starts);
        auto l_commands = services.resolve<akashi::CommandRegistry>(QStringLiteral("akashi.commands"));
        const bool l_registered = l_commands->registerCommand(
            l_spec, [](akashi::CommandContext &) {}, id());

        services.registerService(std::make_shared<FixtureService>(), id());
        if (auto l_packets = services.resolve<akashi::PacketService>(QStringLiteral("akashi.packets"))) {
            l_packets->handlers().registerHandler({QStringLiteral("FX")}, std::make_shared<FixtureHandler>(), id());
            l_packets->codecs().registerCodec(
                QStringLiteral("FX"), [](const akashi::ClientProfile &) { return true; }, 0,
                std::make_shared<akashi::DropCodec>(), id());
        }
        if (auto l_config = services.resolve<akashi::ConfigStore>(QStringLiteral("akashi.config"))) {
            l_config->declarePlugin(id(), {akashi::ConfigEntry(QStringLiteral("number"), 5, QStringLiteral("A number."),
                                                               [](const QVariant &) { return true; })});
        }
        if (auto l_config = services.resolve<akashi::ConfigStore>(QStringLiteral("akashi.config"))) {
            // Into a file that is not the plugin's own, so it outlives it.
            l_config->setValue(QStringLiteral("shared"), QStringLiteral("left"),
                               QVariant::fromValue(QVariantMap{{QStringLiteral("text"), QVariant::fromValue(QStringLiteral("by the plugin"))}}));
        }
        if (FIXTURE_REGISTERS_TYPE) {
            qRegisterMetaType<FixtureType>();
        }
        return l_registered && FIXTURE_STARTS;
    }
    void shutdown(akashi::ServiceRegistry &) override {}
};

#include "fixture_plugin.moc"
