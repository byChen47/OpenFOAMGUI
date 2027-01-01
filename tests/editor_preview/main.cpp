#include "codeeditor.h"
#include "wbtheme.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QFile>
#include <QKeyEvent>
#include <QPainter>
#include <QPixmap>
#include <QTextCursor>
#include <QTimer>
#include <QVBoxLayout>

// Offscreen preview used to inspect and document the VS Code-style completion
// card.  It opens a CodeEditor on a real dictionary, types a snippet on a new
// line and composites the visible QCompleter popup over the editor.
//   editor_preview <file> <out.png> [typed]     (default typed: "write")
// A trailing space in `typed` is sent as a real Space key, which in an
// OpenFOAM dictionary opens the selectable settings of the keyword just typed
// (e.g. "writeControl " or "type ").
int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    const QStringList args = app.arguments();
    if (args.size() < 3) {
        qWarning("usage: editor_preview <file> <out.png> [typed]");
        return 2;
    }
    const QString source = args.at(1);
    const QString outPath = args.at(2);
    const QString typed = args.size() > 3 ? args.at(3) : QStringLiteral("write");

    QWidget win;
    win.setWindowTitle(QStringLiteral("OpenFOAM Workbench — controlDict"));
    win.resize(1180, 650);
    win.setStyleSheet(WbTheme::styleSheet());
    auto *layout = new QVBoxLayout(&win);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto *editor = new CodeEditor(&win);
    editor->setObjectName(QStringLiteral("WbCodeEditor"));
    editor->setFileName(source);
    editor->setLanguage(FileLanguage::OpenFOAM);
    editor->setFont(WbTheme::monoFont(13));
    QFile file(source);
    if (file.open(QIODevice::ReadOnly))
        editor->setPlainText(QString::fromUtf8(file.readAll()));
    layout->addWidget(editor);
    win.show();

    QTimer::singleShot(650, &win, [editor, typed]() {
        editor->setFocus();
        QTextCursor cursor = editor->textCursor();
        cursor.movePosition(QTextCursor::End);
        editor->setTextCursor(cursor);
        QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, QStringLiteral("\r"));
        QApplication::sendEvent(editor, &enter);
        for (const QChar ch : typed) {
            if (ch == QLatin1Char(' ')) {
                QKeyEvent key(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier, QStringLiteral(" "));
                QApplication::sendEvent(editor, &key);
            } else {
                QKeyEvent key(QEvent::KeyPress, 0, Qt::NoModifier, QString(ch));
                QApplication::sendEvent(editor, &key);
            }
        }
    });
    QTimer::singleShot(1750, &win, [&win, editor, outPath, &app]() {
        QPixmap canvas = win.grab();
        QWidget *popup = nullptr;
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            if (widget != &win && widget->isVisible() && qobject_cast<QAbstractItemView *>(widget)) {
                popup = widget;
                break;
            }
        }
        if (popup) {
            const QPoint pos = popup->mapToGlobal(QPoint(0, 0)) - win.mapToGlobal(QPoint(0, 0));
            QPainter painter(&canvas);
            painter.setRenderHint(QPainter::Antialiasing, true);
            const QRectF card(pos.x() + 0.5, pos.y() + 4.5, popup->width() - 1.0, popup->height() - 1.0);
            // Soft shadow + the same white card the stylesheet paints on screen
            // (grab() omits the background because the popup is translucent).
            for (int i = 4; i >= 1; --i) {
                painter.setPen(Qt::NoPen);
                painter.setBrush(QColor(20, 40, 70, 16));
                painter.drawRoundedRect(card.adjusted(-i * 0.5, -i * 0.5 + 2, i * 0.5, i * 0.5 + 2), 8.0, 8.0);
            }
            painter.setPen(QPen(QColor("#C9D4E2"), 1.0));
            painter.setBrush(QColor("#FFFFFF"));
            painter.drawRoundedRect(card, 8.0, 8.0);
            painter.drawPixmap(pos, popup->grab());
        } else {
            qWarning("completion popup was not visible");
        }
        canvas.save(outPath, "PNG");
        if (!popup)
            return app.exit(3);
        return app.exit(0);
    });
    return app.exec();
}
