/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef OKULAR_PDFTEXTFORMATPANEL_H
#define OKULAR_PDFTEXTFORMATPANEL_H
#include "pdfeditmodel.h"
#include <QFrame>
class QFontComboBox;
class QComboBox;
class QDoubleSpinBox;
class QToolButton;
class QLabel;
class QTextEdit;
void pdfEditApplyPlainTextStyle(QTextEdit *editor, const QFont &font, const QColor &color);

bool pdfEditFocusIsInTextSession(const QWidget *focus, const QWidget *editor, const QWidget *panel);

class PdfTextFormatPanel : public QFrame
{
    Q_OBJECT
public:
    explicit PdfTextFormatPanel(QWidget *parent = nullptr);
    ~PdfTextFormatPanel() override;
    void setTextStyle(const PdfEditItem &style);
    PdfEditItem textStyle() const;
    void setOverflow(bool overflow);
    void toggleBold();
    void toggleItalic();
    void toggleUnderline();
Q_SIGNALS:
    void formatChanged();
    void fitRequested();

private:
    void refreshControls();
    void refreshStyles();
    void commitFamily();
    PdfEditItem m_style;
    bool m_updating = false;
    QFontComboBox *m_family;
    QComboBox *m_variant;
    QDoubleSpinBox *m_size;
    QToolButton *m_bold;
    QToolButton *m_italic;
    QToolButton *m_underline;
    QToolButton *m_strike;
    QToolButton *m_color;
    QToolButton *m_fit;
    QLabel *m_sample;
    QLabel *m_status;
};
#endif
