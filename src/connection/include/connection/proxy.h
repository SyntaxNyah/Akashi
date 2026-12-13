#pragma once

#include "connection/export.h"

#include <QByteArray>
#include <QHostAddress>
#include <QList>
#include <QString>
#include <QStringList>

#include <utility>

class QNetworkRequest;

namespace akashi {

// The networks whose proxies may say who is really connecting: an address and
// the length of its prefix. This computer is always trusted.
using TrustedProxyList = QList<std::pair<QHostAddress, int>>;

// Reads addresses and networks separated by commas, like
// "192.168.1.5, 10.0.0.0/8". What cannot be read goes into f_invalid.
CONNECTION_EXPORT TrustedProxyList parseTrustedProxies(const QString &f_text, QStringList *f_invalid = nullptr);

CONNECTION_EXPORT bool isTrustedProxy(const QHostAddress &f_peer, const TrustedProxyList &f_trusted);

// Who is really connecting. Only a trusted proxy is believed. It adds the
// address it saw at the end of the header, so the last one counts that is not
// another trusted proxy; those before come from the client, who can write
// anything there.
//
// f_header is the one that the proxy writes. A client could send any other.
// When it is empty this takes x-forwarded-for, or x-real-ip if there is none.
CONNECTION_EXPORT QHostAddress realAddress(const QHostAddress &f_peer, const QNetworkRequest &f_request, const TrustedProxyList &f_trusted,
                                           const QByteArray &f_header = {});

// True when the proxy has to be told apart from a client by f_header, because
// it only sends x-real-ip.
CONNECTION_EXPORT bool isProxyHeaderUnsure(const QHostAddress &f_peer, const QNetworkRequest &f_request, const TrustedProxyList &f_trusted, const QByteArray &f_header);

} // namespace akashi
