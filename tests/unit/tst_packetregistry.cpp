// AI-generated: written by Claude.
#include "packets/packet_registry.h"

#include <QTest>

namespace tests {
namespace unittests {

using namespace akashi;

// A handler that does nothing; the tests only care about registration.
static void nothing(const Packet &, ClientIdentity &) {}

class tst_PacketRegistry : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void registerAndLookUp();
    void duplicateHeaderIsRefused();
    void badRegistrationsAreRefused();
    void unknownHeaderGivesNothing();
    void unregisterAllRemovesOwnersHandlers();
};

void tst_PacketRegistry::registerAndLookUp()
{
    PacketRegistry l_registry;
    QVERIFY(l_registry.registerHandler({"HI", "KICK"}, nothing));

    const auto l_spec = l_registry.spec("HI");
    QVERIFY(l_spec.has_value());
    QCOMPARE(l_spec->required_permission, QString("KICK"));
    QVERIFY(l_registry.handler("HI"));
}

void tst_PacketRegistry::duplicateHeaderIsRefused()
{
    PacketRegistry l_registry;
    QVERIFY(l_registry.registerHandler({"HI", "FIRST"}, nothing));
    QVERIFY(!l_registry.registerHandler({"HI", "SECOND"}, nothing));

    // The first registration stays untouched.
    QCOMPARE(l_registry.spec("HI")->required_permission, QString("FIRST"));
}

void tst_PacketRegistry::badRegistrationsAreRefused()
{
    PacketRegistry l_registry;
    QVERIFY(!l_registry.registerHandler({"", {}}, nothing));
    QVERIFY(!l_registry.registerHandler({"HI", {}}, nullptr));
    QVERIFY(!l_registry.spec("HI").has_value());
}

void tst_PacketRegistry::unknownHeaderGivesNothing()
{
    PacketRegistry l_registry;
    QVERIFY(!l_registry.spec("MS").has_value());
    QVERIFY(!l_registry.handler("MS"));
}

void tst_PacketRegistry::unregisterAllRemovesOwnersHandlers()
{
    PacketRegistry l_registry;
    QVERIFY(l_registry.registerHandler({"HI", {}}, nothing, "myplugin"));
    QVERIFY(l_registry.registerHandler({"ID", {}}, nothing, "myplugin"));
    QVERIFY(l_registry.registerHandler({"MS", {}}, nothing, "core"));

    l_registry.unregisterAll("myplugin");
    QVERIFY(!l_registry.spec("HI").has_value());
    QVERIFY(!l_registry.spec("ID").has_value());
    QVERIFY(l_registry.spec("MS").has_value());

    // The header is free again after its owner is gone.
    QVERIFY(l_registry.registerHandler({"HI", {}}, nothing));
}

}
}

QTEST_GUILESS_MAIN(tests::unittests::tst_PacketRegistry)

#include "tst_packetregistry.moc"
