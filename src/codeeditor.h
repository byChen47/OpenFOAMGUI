#ifndef CODEEDITOR_H
#define CODEEDITOR_H

#include <QPlainTextEdit>
#include "languagedetector.h"
#include "ofintellisense.h"

class LineNumberArea;
class OFHighlighter;
class QCompleter;
class QStandardItemModel;

class CodeEditor : public QPlainTextEdit
{
    Q_OBJECT

public:
    explicit CodeEditor(QWidget *parent = nullptr);

    void lineNumberAreaPaintEvent(QPaintEvent *event);
    int  lineNumberAreaWidth() const;

    void setFileName(const QString &path) { m_filePath = path; }
    QString fileName() const { return m_filePath; }

    void setLanguage(FileLanguage lang);
    FileLanguage language() const { return m_language; }

protected:
    void resizeEvent(QResizeEvent *event) override;
    void keyPressEvent(QKeyEvent *e) override;

private slots:
    void updateLineNumberAreaWidth(int newBlockCount);
    void updateLineNumberArea(const QRect &rect, int dy);
    void highlightCurrentLine();
    void insertCompletion(const QString &text);

private:
    // Value position of an OpenFOAM dictionary entry at the cursor: the
    // keyword before the whitespace (or "=") and the partially typed value.
    struct ValueContext
    {
        bool active = false;
        QString keyword;
        QString prefix;
        int valueStart = 0; // block-relative offset where the value text begins
    };

    void setupCompleter();
    QString completionPrefix() const;
    ValueContext openFoamValueContext() const;
    void triggerCompletion(bool force);
    QList<OFSuggestion> completionSuggestions() const;
    void populateCompletionModel(const QList<OFSuggestion> &entries);
    void handleAutoIndent(QKeyEvent *e = nullptr);
    void handleBraceCompletion();

    QWidget *m_lineNumberArea;
    OFHighlighter *m_highlighter;
    QCompleter *m_completer = nullptr;
    QStandardItemModel *m_completionModel = nullptr;
    QString m_filePath;
    FileLanguage m_language = FileLanguage::Unknown;
    bool m_acCpp = true;
    bool m_acPython = true;
    bool m_acOF = true;
    // Set while the popup lists the selectable settings of the keyword before
    // the cursor (after Space / while typing a value).  Accepting a suggestion
    // then replaces the value text from m_valueInsertStart instead of the
    // trailing identifier.
    bool m_valueCompletion = false;
    int m_valueInsertStart = -1;
};

#endif // CODEEDITOR_H
