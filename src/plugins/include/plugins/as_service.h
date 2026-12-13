#pragma once

#include "akashi/service.h"

#include <QString>

#include <utility>

namespace akashi {

// Puts a class that is no Service into the ServiceRegistry. PluginContext
// looks for three of them: a ConfigStore called "akashi.config", a
// CommandRegistry called "akashi.commands" and a Log called "akashi.log".
// What a program leaves out, its plugins cannot use.
//
//   registry.registerService(std::make_shared<AsService<CommandRegistry>>("akashi.commands"));
template <typename T>
class AsService : public T, public Service
{
  public:
    template <typename... Arguments>
    explicit AsService(const QString &f_service_id, Arguments &&...f_arguments) :
        T(std::forward<Arguments>(f_arguments)...),
        m_service_id(f_service_id)
    {}

    QString serviceId() const override { return m_service_id; }
    ServiceVersion serviceVersion() const override { return {1, 0, 0}; }

  private:
    QString m_service_id;
};

} // namespace akashi
