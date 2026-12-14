#include "core/core_text_filters.h"

#include "core/medieval_parser.h"
#include "core/text_data.h"
#include "core/text_filter_registry.h"
#include "shared/random.h"

#include <QRandomGenerator>
#include <QRegularExpression>

#include <algorithm>
#include <functional>

namespace akashi {

static std::optional<QString> shake(const QString &f_text)
{
    QStringList l_words = f_text.split(QStringLiteral(" "));
    std::shuffle(l_words.begin(), l_words.end(), *QRandomGenerator::global());
    return l_words.join(QStringLiteral(" "));
}

static std::optional<QString> disemvowel(const QString &f_text)
{
    static const QRegularExpression l_vowels(QStringLiteral("[AEIOUaeiou]"));
    return QString(f_text).remove(l_vowels);
}

CoreTextFilters::CoreTextFilters(const TextData &f_texts) :
    m_texts(f_texts)
{}

CoreTextFilters::~CoreTextFilters() = default;

void CoreTextFilters::registerIn(TextFilterRegistry &f_registry)
{
    const QString l_owner = QStringLiteral("core");
    // The word filter guards both chats. The punishments are for IC only, so
    // /gimp and the like never touch OOC.
    f_registry.registerFilter(QStringLiteral("word-filter"), 100, std::bind_front(&CoreTextFilters::filterWords, this), true, l_owner, {TextChannel::Ic, TextChannel::Ooc});
    f_registry.registerFilter(QStringLiteral("gimped"), 200, std::bind_front(&CoreTextFilters::gimp, this), false, l_owner);
    f_registry.registerFilter(QStringLiteral("medieval"), 300, std::bind_front(&CoreTextFilters::makeMedieval, this), false, l_owner);
    f_registry.registerFilter(QStringLiteral("shaken"), 400, &shake, false, l_owner);
    f_registry.registerFilter(QStringLiteral("disemvoweled"), 500, &disemvowel, false, l_owner);
}

void CoreTextFilters::loadMedievalWords(const QString &f_path) { m_medieval = std::make_unique<MedievalParser>(f_path); }

std::optional<QString> CoreTextFilters::filterWords(const QString &f_text) const
{
    QString l_result = f_text;
    for (const QRegularExpression &l_word : m_texts.filters) {
        l_result.replace(l_word, QStringLiteral("❌"));
    }
    return l_result;
}

std::optional<QString> CoreTextFilters::gimp(const QString &f_text) const
{
    // With an empty gimp.txt there is nothing to say instead. Returning nothing
    // would drop the message and mute the player.
    return m_texts.gimps.isEmpty() ? f_text : randomEntry(m_texts.gimps);
}

std::optional<QString> CoreTextFilters::makeMedieval(const QString &f_text) const { return m_medieval->degrootify(f_text); }

} // namespace akashi
