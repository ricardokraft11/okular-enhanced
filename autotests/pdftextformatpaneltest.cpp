/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "../part/pdftextformatpanel.h"
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFontDatabase>
#include <QLineEdit>
#include <QSignalSpy>
#include <QTest>
#include <QTextEdit>
#include <QToolButton>

class PdfTextFormatPanelTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void formattingPreservesTypingUndoAndCursor()
    {
        QTextEdit editor;
        editor.setAcceptRichText(false);
        editor.setPlainText(QStringLiteral("Hello"));
        editor.moveCursor(QTextCursor::End);
        QTest::keyClicks(&editor, QStringLiteral(" world"));
        const int cursor = editor.textCursor().position();
        QFont font(QStringLiteral("DejaVu Sans"));
        font.setPointSizeF(24);
        font.setBold(true);
        pdfEditApplyPlainTextStyle(&editor, font, QColor(Qt::blue));
        QCOMPARE(editor.textCursor().position(), cursor);
        QCOMPARE(editor.document()->defaultFont().pointSizeF(), 24.0);
        editor.undo();
        QCOMPARE(editor.toPlainText(), QStringLiteral("Hello"));
    }
    void syncingDoesNotEmitOrFlattenWeight()
    {
        PdfTextFormatPanel panel;
        QSignalSpy spy(&panel, &PdfTextFormatPanel::formatChanged);
        PdfEditItem item;
        item.type = PdfEditItem::Type::TextBox;
        item.fontFamily = QStringLiteral("DejaVu Sans");
        item.fontWeight = 300;
        item.fontStyleName = QStringLiteral("ExtraLight");
        item.fontSize = 19.5;
        panel.setTextStyle(item);
        QCOMPARE(spy.size(), 0);
        panel.findChild<QDoubleSpinBox *>(QStringLiteral("textFontSize"))->setValue(20);
        QCOMPARE(spy.size(), 1);
        QCOMPARE(panel.textStyle().fontWeight, 300);
        QCOMPARE(panel.textStyle().fontStyleName, QStringLiteral("ExtraLight"));
    }
    void fontSizeTypingCommitsOnceAndKeepsFocusSession()
    {
        QWidget window;
        PdfTextFormatPanel panel(&window);
        QTextEdit editor(&window);
        QWidget outside;
        auto *size = panel.findChild<QDoubleSpinBox *>(QStringLiteral("textFontSize"));
        window.show();
        panel.show();
        size->setFocus();
        QSignalSpy spy(&panel, &PdfTextFormatPanel::formatChanged);
        size->selectAll();
        QTest::keyClicks(size, QStringLiteral("72"));
        QCOMPARE(spy.size(), 0);
        QTest::keyClick(size, Qt::Key_Return);
        QCOMPARE(spy.size(), 1);
        QCOMPARE(panel.textStyle().fontSize, 72.0);
        QVERIFY(pdfEditFocusIsInTextSession(size->findChild<QLineEdit *>(), &editor, &panel));
        QVERIFY(pdfEditFocusIsInTextSession(editor.viewport(), &editor, &panel));
        QVERIFY(!pdfEditFocusIsInTextSession(&outside, &editor, &panel));
    }
    void namedStylesAndRealInstalledFontsAreAvailable()
    {
        PdfTextFormatPanel panel;
        const auto *family = panel.findChild<QComboBox *>(QStringLiteral("textFontFamily"));
        QVERIFY(family->isEditable());
        QVERIFY(family->count() > 0);
        auto *style = panel.findChild<QComboBox *>(QStringLiteral("textFontStyle"));
        PdfEditItem item;
        item.fontFamily = QStringLiteral("DejaVu Sans");
        panel.setTextStyle(item);
        QCOMPARE(style->count(), QFontDatabase::styles(item.fontFamily).size());
        panel.toggleBold();
        QCOMPARE(panel.textStyle().fontWeight, 700);
        panel.toggleItalic();
        QVERIFY(panel.textStyle().fontItalic);
        panel.setOverflow(true);
        QVERIFY(panel.findChild<QToolButton *>(QStringLiteral("textFitBox"))->isEnabled());
        const QString path = qEnvironmentVariable("OKULAR_TEXT_PANEL_SCREENSHOT");
        panel.resize(330, 610);
        panel.show();
        QTest::qWait(50);
        if (!path.isEmpty())
            QVERIFY(panel.grab().save(path));
    }
};
QTEST_MAIN(PdfTextFormatPanelTest)
#include "pdftextformatpaneltest.moc"
