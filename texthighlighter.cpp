#include "texthighlighter.h"
#include <QTextBlock>
#include <QTextDocument>

TextHighlighter::TextHighlighter(QTextDocument *document,
                                 ISpellChecker *checker)
    : QSyntaxHighlighter(document), m_spellChecker(checker) {
  m_misspelledFormat.setUnderlineStyle(QTextCharFormat::WaveUnderline);
  m_misspelledFormat.setUnderlineColor(QColor(239, 68, 68)); // Clean vivid red

  if (document) {
    connect(document, &QTextDocument::contentsChange, this,
            [this](int position, int charsRemoved, int charsAdded) {
              int prevCursorDocPos = -1;
              if (m_cursorBlockNumber >= 0 && this->document()) {
                const QTextBlock b =
                    this->document()->findBlockByNumber(m_cursorBlockNumber);
                if (b.isValid())
                  prevCursorDocPos = b.position() + m_cursorPositionInBlock;
              }

              m_pendingEditCursorPos = -1;
              if (charsAdded == 1 && charsRemoved == 0) {
                const QChar ch = this->document()->characterAt(position);
                if (ch.isLetter() || ch == '\'') {
                  m_activelyTyping = true;
                  m_pendingEditCursorPos = position + 1;
                  return;
                }
              } else if (charsRemoved == 1 && charsAdded == 0) {
                m_activelyTyping = true;
                // Backspace removes before the cursor (cursor moves to position);
                // Delete removes at the cursor (cursor position does not change).
                if (prevCursorDocPos > position)
                  m_pendingEditCursorPos = position;
                return;
              }
              m_activelyTyping = false;
            });
  }
}

void TextHighlighter::highlightBlock(const QString &text) {

  if (!m_spellChecker)
    return;

  int cursorPos = -1;
  if (currentBlock().blockNumber() == m_cursorBlockNumber)
    cursorPos = m_cursorPositionInBlock;

  int start = 0;
  const int length = text.length();

  for (int i = 0; i <= length; ++i) {
    bool isWordChar = false;
    if (i < length) {
      QChar ch = text[i];
      if (ch.isLetter()) {
        isWordChar = true;
      } else if (ch == '\'' && i > start && i + 1 < length &&
                 text[i + 1].isLetter()) {
        isWordChar = true;
      }
    }

    if (isWordChar)
      continue;

    const int wordLen = i - start;
    if (wordLen >= 2) {
      // While the user is actively typing or editing a word, skip spellchecking
      // until they finish the word or navigate away. Once finished/underlined,
      // moving the caret back onto the word keeps the underline visible.
      if (m_activelyTyping && cursorPos >= start && cursorPos <= i) {
        start = i + 1;
        continue;
      }

      const QString word = text.mid(start, wordLen);
      const QString lower = word.toLower();
      const int blockNum = currentBlock().blockNumber();
      const bool isIgnoredOnce =
          m_ignoredOncePositions.contains({blockNum, start});

      if (isIgnoredOnce || m_validWords.contains(word) ||
          m_validWords.contains(lower)) {
        // Correct or ignored word, do nothing
      } else if (m_suggestionCache.contains(word) ||
                 m_suggestionCache.contains(lower)) {
        setFormat(start, wordLen, m_misspelledFormat);
      } else {
        // Pass k = 0 during line rendering so suggestions are not computed
        // synchronously
        const CheckResult result =
            m_spellChecker->checkWord(word.toStdString(), 0);
        if (result.isCorrect) {
          m_validWords.insert(word);
        } else {
          m_suggestionCache.insert(word, {});
          setFormat(start, wordLen, m_misspelledFormat);
        }
      }
    }
    start = i + 1;
  }
}

bool TextHighlighter::isMisspelled(const QString &word) const {
  if (word.length() < 2)
    return false;
  if (m_suggestionCache.contains(word) ||
      m_suggestionCache.contains(word.toLower()))
    return true;
  if (m_validWords.contains(word) || m_validWords.contains(word.toLower()))
    return false;
  if (m_spellChecker) {
    const CheckResult result = m_spellChecker->checkWord(word.toStdString(), 0);
    if (result.isCorrect) {
      m_validWords.insert(word);
      return false;
    } else {
      return true;
    }
  }
  return false;
}

QStringList TextHighlighter::getSuggestionsFor(const QString &word) const {
  if (m_suggestionCache.contains(word) &&
      !m_suggestionCache.value(word).isEmpty())
    return m_suggestionCache.value(word);
  if (m_suggestionCache.contains(word.toLower()) &&
      !m_suggestionCache.value(word.toLower()).isEmpty())
    return m_suggestionCache.value(word.toLower());

  // Compute suggestions on-demand only for the hovered word
  if (m_spellChecker) {
    const CheckResult result = m_spellChecker->checkWord(word.toStdString(), 5);
    if (!result.isCorrect) {
      QStringList suggestions;
      for (const auto &s : result.corrections)
        suggestions << QString::fromStdString(s);
      m_suggestionCache.insert(word, suggestions);
      return suggestions;
    }
  }
  return {};
}

void TextHighlighter::addWordToDictionary(const QString &word) {
  if (m_spellChecker)
    m_spellChecker->addToDictionary(word.toStdString());

  m_suggestionCache.remove(word);
  m_suggestionCache.remove(word.toLower());
  m_validWords.insert(word);
  m_validWords.insert(word.toLower());

  rehighlight();
}

void TextHighlighter::ignoreWordOnce(int blockNumber, int positionInBlock) {
  m_ignoredOncePositions.insert({blockNumber, positionInBlock});
  refreshBlock(blockNumber);
}

void TextHighlighter::ignoreWordAll(const QString &word) {
  // Remove from bad-word cache so the underline disappears
  m_suggestionCache.remove(word);
  m_suggestionCache.remove(word.toLower());
  // Mark as valid for this session only (not persisted to spell checker)
  m_validWords.insert(word);
  m_validWords.insert(word.toLower());
  rehighlight();
}

void TextHighlighter::ignoreWord(const QString &word) { ignoreWordAll(word); }

bool TextHighlighter::isIgnoredOnce(int blockNumber,
                                    int positionInBlock) const {
  return m_ignoredOncePositions.contains({blockNumber, positionInBlock});
}

void TextHighlighter::setCursorPosition(int blockNumber, int positionInBlock) {
  int docPos = -1;
  if (document()) {
    const QTextBlock b = document()->findBlockByNumber(blockNumber);
    if (b.isValid())
      docPos = b.position() + positionInBlock;
  }

  if (m_pendingEditCursorPos >= 0 && docPos == m_pendingEditCursorPos) {
    m_pendingEditCursorPos = -1;
  } else {
    m_pendingEditCursorPos = -1;
    m_activelyTyping = false;
  }

  int prevBlock = m_cursorBlockNumber;
  m_cursorBlockNumber = blockNumber;
  m_cursorPositionInBlock = positionInBlock;

  if (prevBlock >= 0 && prevBlock != blockNumber) {
    refreshBlock(prevBlock);
  }
  refreshBlock(blockNumber);
}

void TextHighlighter::refreshBlock(int blockNumber) {
  if (blockNumber < 0 || !document())
    return;
  const QTextBlock block = document()->findBlockByNumber(blockNumber);
  if (block.isValid())
    rehighlightBlock(block);
}
