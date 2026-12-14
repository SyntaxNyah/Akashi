// AI-generated: written by Claude.
#include "core/plugin_call.h"

#include "akashi/logging_categories.h"

#include <exception>

namespace akashi {

Refusal reportFailure(const QString &f_who, const QString &f_what, const QString &f_error)
{
    qCCritical(akashiPlugins).noquote() << f_who << "failed in" << f_what + ":" << f_error;
    return f_who + QStringLiteral(" failed, so this was not done.");
}

// The one place that expects exceptions: a plugin can be built from anything.
Refusal callPlugin(const QString &f_who, const QString &f_what, const std::function<Refusal()> &f_call)
{
    QString l_error = QStringLiteral("unknown error");
    try {
        return f_call();
    } catch (const std::exception &l_exception) {
        l_error = QString::fromUtf8(l_exception.what());
    } catch (...) {
    }
    return reportFailure(f_who, f_what, l_error);
}

} // namespace akashi
