#ifndef TEXTHIGHLIGHTER_H
#define TEXTHIGHLIGHTER_H

#include "ispellchecker.h"
#include <QHash>
#include <QPair>
#include <QSet>
#include <QStringList>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>

class TextHighlighter : public QSyntaxHighlighter {
  Q_OBJECT

public:
  explicit TextHighlighter(QTextDocument *document, ISpellChecker *checker);

  QStringList getSuggestionsFor(const QString &word) const;
  bool isMisspelled(const QString &word) const;
  bool isIgnoredOnce(int blockNumber, int positionInBlock) const;
  void addWordToDictionary(const QString &word); // persists to dictionary
  void
  ignoreWord(const QString &word); // backward-compatible: calls ignoreWordAll
  void ignoreWordOnce(int blockNumber, int positionInBlock);
  void ignoreWordAll(const QString &word);
  void setCursorPosition(int blockNumber, int positionInBlock);

protected:
  void highlightBlock(const QString &text) override;

private:
  void refreshBlock(int blockNumber);

  ISpellChecker *m_spellChecker = nullptr;

  mutable QHash<QString, QStringList>
      m_suggestionCache;              // misspelled word -> corrections
  mutable QSet<QString> m_validWords; // words already confirmed correct
  QSet<QPair<int, int>>
      m_ignoredOncePositions; // (blockNumber, positionInBlock)

  QTextCharFormat m_misspelledFormat;

  int m_cursorBlockNumber = -1;
  int m_cursorPositionInBlock = -1;
    bool m_activelyTyping = false;
    int m_pendingEditCursorPos = -1;
};

#endif // TEXTHIGHLIGHTER_H