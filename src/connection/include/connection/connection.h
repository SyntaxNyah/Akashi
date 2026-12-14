#pragma once

#include "connection/export.h"

#include <QHostAddress>
#include <QObject>
#include <QWebSocketProtocol>

class QTimer;
class QWebSocket;

namespace akashi {

// How a connection ended. CLEAN means somebody chose to end it, on either
// side. LOST means it dropped: a network problem, a crash, or no answer.
enum class DisconnectKind
{
    Clean,
    Lost,
};

// One WebSocket connection that is already open, on the server's side or the
// client's. It moves text and does not look at it.
//
// It checks by itself whether the other side still answers, and closed() comes
// exactly once however the connection ends, and never from inside close().
class CONNECTION_EXPORT Connection : public QObject
{
    Q_OBJECT

  public:
    // Takes over the socket. f_peer_address is who is on the other side, which
    // behind a proxy is not the socket's own address.
    Connection(QWebSocket *f_socket, const QHostAddress &f_peer_address, QObject *parent = nullptr);
    ~Connection() override;

    virtual QHostAddress peerAddress() const;

    // False as soon as the connection is closing. A connection can already be
    // over when it is handed to you, so ask before waiting for closed().
    virtual bool isOpen() const;

    // Does nothing once the connection is closing.
    virtual void send(const QString &f_text);

    // Ends the connection. No text arrives after this. If the other side does
    // not answer, the connection is dropped after ten seconds.
    virtual void close();

    // The most bytes one incoming text may have; the connection is closed when
    // the other side sends more.
    void setMaxTextSize(quint64 f_bytes);

  Q_SIGNALS:
    void textReceived(const QString &f_text);
    void closed(akashi::DisconnectKind f_kind);

  protected:
    // Without a socket, for a test that stands in for the network.
    explicit Connection(QObject *parent = nullptr);

  private:
    void onDisconnected();
    void checkAlive();
    void startGracePeriod();
    void drop(DisconnectKind f_kind);
    void report(DisconnectKind f_kind);

    QWebSocket *m_socket = nullptr;
    QHostAddress m_peer_address;
    QTimer *m_ping_timer = nullptr;
    QTimer *m_grace_timer = nullptr;
    int m_unanswered_pings = 0;
    bool m_closing = false;
    bool m_reported = false;
};

} // namespace akashi
