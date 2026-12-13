// AI-generated: written by Claude.
#include "packets/ic.h"
#include "packets/packet_registry.h"
#include "testtools/fake_packet_context.h"

#include <QTest>

namespace tests {
namespace unittests {

using akashi::FakeContext;
using akashi::Packet;

// What happens with a message is in tst_ic_chat.cpp.
class tst_Ic : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void passesOnWhatThePlayerSays();

  private:
    static void run(const QStringList &f_fields, FakeContext &f_context)
    {
        akashi::PacketRegistry l_handlers;
        akashi::registerIcPackets(l_handlers);
        l_handlers.handler("MS")->handle(Packet("MS", f_fields), f_context);
    }
};

void tst_Ic::passesOnWhatThePlayerSays()
{
    QStringList l_fields = {"1", "-", "Phoenix", "normal", "Hello there", "def", "1", "0", "0", "0", "0", "0", "0", "0", "0"};
    FakeContext l_context;
    run(l_fields, l_context);
    QCOMPARE(l_context.ic_messages.size(), 1);
    QCOMPARE(l_context.ic_messages.first().message_text, QString("Hello there"));

    // Not as the character of somebody else, and not with half a packet.
    l_fields[8] = "2";
    run(l_fields, l_context);
    run({"1", "-"}, l_context);
    QCOMPARE(l_context.ic_messages.size(), 1);
}

} // namespace unittests
} // namespace tests

QTEST_GUILESS_MAIN(tests::unittests::tst_Ic)

#include "tst_ic.moc"
