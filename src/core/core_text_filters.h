#pragma once

#include <QString>

#include <memory>
#include <optional>

class MedievalParser;

namespace akashi {

struct TextData;
class TextFilterRegistry;

// The text filters of the server itself: the word filter, and what the
// punishments /gimp, /medieval, /shake and /disemvowel do to a message.
class CoreTextFilters
{
  public:
    explicit CoreTextFilters(const TextData &f_texts);
    ~CoreTextFilters();

    void registerIn(TextFilterRegistry &f_registry);
    // Reads the words that medieval messages are made of.
    void loadMedievalWords(const QString &f_path);

  private:
    std::optional<QString> filterWords(const QString &f_text) const;
    std::optional<QString> gimp(const QString &f_text) const;
    std::optional<QString> makeMedieval(const QString &f_text) const;

    const TextData &m_texts;
    std::unique_ptr<MedievalParser> m_medieval;
};

} // namespace akashi
