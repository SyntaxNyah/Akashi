// AI-generated: written by Claude.
// One source, built several times by the test CMake file with a different
// manifest and behaviour each, so the plugin manager tests can swap one
// real library for another.
#include "akashi/plugin.h"
#include "core/service_registry.h"
#include "proto/packet_service.h"
#include "settings/config_store.h"

#include <QMetaType>

// Something of the plugin's own that core could be left holding.
struct FixtureType
{
    int value = 0;
};

class FixtureHandler : public akashi::PacketHandler
{
  public:
    void handle(const akashi::Message &, akashi::PacketContext &) const override {}
};

class FixtureService : public akashi::Service
{
  public:
    QString serviceId() const override { return QStringLiteral("test.service"); }
    akashi::ServiceVersion serviceVersion() const override { return {1, 0, 0}; }
};

#ifdef FIXTURE_OLD_SDK
#define FIXTURE_IID "org.akashi.Plugin/1"
#else
#define FIXTURE_IID AkashiPlugin_iid
#endif

class FixturePlugin : public QObject, public akashi::Plugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID FIXTURE_IID FILE "fixture_plugin.json")
    Q_INTERFACES(akashi::Plugin)

  public:
    bool start(akashi::PluginContext &f_context) override
    {
        // The description comes from the compiled code, not the manifest,
        // so a test can tell which build is really running. The counter
        // only ever reads 1 when every start gets fresh static variables.
        static int s_starts = 0;
        akashi::CommandSpec l_spec;
        l_spec.name = QStringLiteral(FIXTURE_ID);
        l_spec.permissions = {QStringLiteral("none")};
        l_spec.description = QStringLiteral(FIXTURE_CODE) + QStringLiteral(" start %1").arg(++s_starts);
        const bool l_added = f_context.addCommand(l_spec, [](akashi::CommandContext &) {});

        f_context.declareSettings({akashi::ConfigEntry(QStringLiteral("number"), 5, QStringLiteral("A number."),
                                                       [](const QVariant &) { return true; })});
        if (f_context.pluginId() == QStringLiteral("test.base")) {
            f_context.offerService(std::make_shared<FixtureService>());
        }

        akashi::ServiceRegistry *l_services = f_context.internals();
        if (auto l_packets = l_services->resolve<akashi::PacketService>(QStringLiteral("akashi.packets"))) {
            l_packets->handlers().registerHandler({QStringLiteral("FX")}, std::make_shared<FixtureHandler>(), f_context.pluginId());
            l_packets->codecs().registerCodec(
                QStringLiteral("FX"), [](const akashi::ClientProfile &) { return true; }, 0,
                std::make_shared<akashi::DropCodec>(), f_context.pluginId());
        }
        if (auto l_config = l_services->resolve<akashi::ConfigStore>(QStringLiteral("akashi.config"))) {
            // Into a file that is not the plugin's own, so it outlives it.
            l_config->setValue(QStringLiteral("shared"), QStringLiteral("left"),
                               QVariant::fromValue(QVariantMap{{QStringLiteral("text"), QVariant::fromValue(QStringLiteral("by the plugin"))}}));
        }
        if (FIXTURE_REGISTERS_TYPE) {
            qRegisterMetaType<FixtureType>();
        }
        return l_added && FIXTURE_STARTS;
    }
};

#include "fixture_plugin.moc"
