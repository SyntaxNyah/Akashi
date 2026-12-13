#pragma once

#include "connection/export.h"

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
// address it saw at the end of x-forwarded-for, so the last one counts; the
// ones before come from the client, who can write anything there.
CONNECTION_EXPORT QHostAddress realAddress(const QHostAddress &f_peer, const QNetworkRequest &f_request, const TrustedProxyList &f_trusted);

} // namespace akashi
