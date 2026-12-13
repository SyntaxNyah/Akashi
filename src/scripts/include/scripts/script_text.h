#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <cstddef>
#include <vector>

// Text between C and Qt, for whoever writes the body of a script function.
namespace akashi {

inline QString toString(const char *f_text, size_t f_length)
{
    return f_text ? QString::fromUtf8(f_text, qsizetype(f_length)) : QString();
}

// What a script function returns. It stays valid until the next call.
const char *giveBytes(const QByteArray &f_bytes, size_t *f_out_length);
const char *giveText(const QString &f_text, size_t *f_out_length);

// Text as C arrays, alive as long as this object.
class CTexts
{
  public:
    explicit CTexts(const QStringList &f_texts)
    {
        for (const QString &l_text : f_texts) {
            m_texts.push_back(l_text.toUtf8());
        }
        for (const QByteArray &l_text : m_texts) {
            m_pointers.push_back(l_text.constData());
            m_lengths.push_back(size_t(l_text.size()));
        }
    }

    int count() const { return int(m_pointers.size()); }
    const char *const *texts() const { return m_pointers.data(); }
    const size_t *lengths() const { return m_lengths.data(); }

  private:
    std::vector<QByteArray> m_texts;
    std::vector<const char *> m_pointers;
    std::vector<size_t> m_lengths;
};

} // namespace akashi
