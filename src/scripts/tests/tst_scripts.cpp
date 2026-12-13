// AI-generated: written by Claude.
#include "akashi/command_call.h"
#include "akashi/plugin_context.h"
#include "akashi/script_functions.h"
#include "commands/command_registry.h"
#include "plugins/as_service.h"
#include "plugins/service_registry.h"
#include "settings/config_store.h"

#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTest>

using namespace akashi;

// A C string as the pointer and length the functions take.
#define TEXT_ARG(f_text) f_text, strlen(f_text)

class TestCall : public CommandCall
{
  public:
    using CommandCall::CommandCall;
    void reply(const QString &f_message) override { replies.append(f_message); }
    bool canPerform(const QString &f_permission) const override { return f_permission == QStringLiteral("roll"); }

    QStringList replies;
};

// The functions a script has in every program, without any script.
class tst_Scripts : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void init();
    void commandsReachTheScript();
    void settingsFallBackAndConvert();
    void filesKeepTheirBytes();
    void missingUsesMakesCallsFail();

  private:
    void makeContext(const QStringList &f_uses);
    AkashiPlugin *plugin() { return scriptHandle(*m_context); }

    std::unique_ptr<QTemporaryDir> m_dir;
    std::unique_ptr<ServiceRegistry> m_services;
    std::shared_ptr<AsService<CommandRegistry>> m_commands;
    std::unique_ptr<PluginContext> m_context;
};

void tst_Scripts::init()
{
    m_dir = std::make_unique<QTemporaryDir>();
    m_services = std::make_unique<ServiceRegistry>();
    m_commands = std::make_shared<AsService<CommandRegistry>>(QStringLiteral("akashi.commands"));
    m_services->registerService(m_commands);
    m_services->registerService(std::make_shared<AsService<ConfigStore>>(QStringLiteral("akashi.config"), m_dir->filePath(QStringLiteral("config"))));
    makeContext({QStringLiteral("commands")});
}

void tst_Scripts::makeContext(const QStringList &f_uses)
{
    PluginInfo l_info;
    l_info.id = QStringLiteral("test.script");
    l_info.uses = f_uses;
    m_context = std::make_unique<PluginContext>(m_services.get(), l_info, m_dir->filePath(QStringLiteral("data")));
}

void tst_Scripts::commandsReachTheScript()
{
    const auto l_handler = [](void *f_data, AkashiCommandContext *f_context, int f_count, const char *const *f_arguments) {
        *static_cast<int *>(f_data) = f_count;
        const QByteArray l_text = QByteArray("rolled ") + f_arguments[0] + (akashi_can_perform(f_context, TEXT_ARG("roll")) ? " fairly" : "");
        akashi_reply(f_context, l_text.constData(), size_t(l_text.size()));
    };
    int l_count = 0;
    QVERIFY(akashi_register_command(plugin(), TEXT_ARG("dice"), TEXT_ARG("<sides>"), TEXT_ARG("Rolls."), l_handler, &l_count, TEXT_ARG(""), 1));
    TestCall l_call(QStringLiteral("dice"), {QStringLiteral("6"), QStringLiteral("x")});
    m_commands->run(l_call);
    QCOMPARE(l_count, 2);
    QCOMPARE(l_call.replies, QStringList{QStringLiteral("rolled 6 fairly")});
}

void tst_Scripts::settingsFallBackAndConvert()
{
    size_t l_length = 0;
    const char *l_value = akashi_config_get(plugin(), TEXT_ARG("sides"), TEXT_ARG("none"), &l_length);
    QCOMPARE(QByteArray(l_value, qsizetype(l_length)), QByteArray("none"));
    QVERIFY(akashi_config_declare(plugin(), TEXT_ARG("sides"), TEXT_ARG("int"), TEXT_ARG("6"), TEXT_ARG("Sides.")));
    QVERIFY(akashi_config_set(plugin(), TEXT_ARG("sides"), TEXT_ARG("20")));
    l_value = akashi_config_get(plugin(), TEXT_ARG("sides"), TEXT_ARG("none"), &l_length);
    QCOMPARE(QByteArray(l_value, qsizetype(l_length)), QByteArray("20"));
    QCOMPARE(m_context->setting(QStringLiteral("sides")).typeId(), int(QMetaType::Int));
}

void tst_Scripts::filesKeepTheirBytes()
{
    QVERIFY(akashi_fs_write(plugin(), TEXT_ARG("a.bin"), "a\0b", 3));
    QVERIFY(akashi_fs_exists(plugin(), TEXT_ARG("a.bin")));
    QVERIFY(!akashi_fs_write(plugin(), TEXT_ARG("../a.bin"), "x", 1));
    size_t l_length = 0;
    const char *l_data = akashi_fs_read(plugin(), TEXT_ARG("a.bin"), &l_length);
    QCOMPARE(QByteArray(l_data, qsizetype(l_length)), QByteArray("a\0b", 3));
}

void tst_Scripts::missingUsesMakesCallsFail()
{
    makeContext({});
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("add \"commands\""));
    QVERIFY(!akashi_register_command(plugin(), TEXT_ARG("dice"), TEXT_ARG(""), TEXT_ARG(""), [](void *, AkashiCommandContext *, int, const char *const *) {}, nullptr, TEXT_ARG(""), 0));
    QVERIFY(!m_commands->contains(QStringLiteral("dice")));
}

QTEST_GUILESS_MAIN(tst_Scripts)
#include "tst_scripts.moc"
