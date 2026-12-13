#pragma once

#include "connection/export.h"

#include <QNetworkRequest>
#include <QObject>
#include <QString>

class QTimer;
class QWebSocket;

namespace akashi {

class Connection;

// The client's side: opens one connection at a time. Every open() is answered
// by connected() or failed(), never both, unless cancel() comes first.
class CONNECTION_EXPORT Connector : public QObject
{
    Q_OBJECT

  public:
    explicit Connector(QObject *parent = nullptr);
    ~Connector() override;

    // The address starts with ws:// or wss://. The request can carry headers,
    // such as the name of the program. Gives up after f_timeout_ms. An attempt
    // that is still running is cancelled.
    void open(const QNetworkRequest &f_request, int f_timeout_ms = 20000);
    void cancel();

  Q_SIGNALS:
    // The connection has no parent: whoever takes the signal owns it.
    void connected(akashi::Connection *f_connection);
    void failed(const QString &f_reason);

  private:
    void fail(const QString &f_reason);

    QWebSocket *m_socket = nullptr; // set while an attempt is running
    QTimer *m_timeout;
};

} // namespace akashi
