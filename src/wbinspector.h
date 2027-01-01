#ifndef WBINSPECTOR_H
#define WBINSPECTOR_H

#include <QColor>
#include <QVector>
#include <QWidget>

class QLabel;
class QScrollArea;
class QVBoxLayout;

struct WbPropItem
{
    QString label;
    QString value;
    bool mono = false;
};

struct WbPropAction
{
    QString id;
    QString text;
    QString icon;
    QString variant;      // "", "primary", "orange", "danger", "ghost"
    bool enabled = true;
};

struct WbPropSection
{
    QString title;
    QString icon;
    QColor color = QColor(0x14, 0x6E, 0xF5);
    QVector<WbPropItem> items;
    QVector<WbPropAction> actions;
};

// Context-sensitive property sheet inspired by STAR-CCM+'s Properties pane.
class WbInspector : public QWidget
{
    Q_OBJECT

public:
    explicit WbInspector(QWidget *parent = nullptr);

    void setHeader(const QString &title, const QString &subtitle,
                   const QString &icon, const QColor &color, const QString &badge = QString());
    void setSections(const QVector<WbPropSection> &sections);
    void setEmpty(const QString &title, const QString &subtitle);

signals:
    void actionTriggered(const QString &id);

private:
    void clearContent();
    QWidget *makeCard(const WbPropSection &section);

    QLabel *m_iconLabel = nullptr;
    QLabel *m_titleLabel = nullptr;
    QLabel *m_subtitleLabel = nullptr;
    QLabel *m_badgeLabel = nullptr;
    QScrollArea *m_scroll = nullptr;
    QWidget *m_content = nullptr;
    QVBoxLayout *m_contentLayout = nullptr;
};

#endif // WBINSPECTOR_H
