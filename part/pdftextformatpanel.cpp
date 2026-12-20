/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "pdftextformatpanel.h"
#include <KLocalizedString>
#include <QColorDialog>
#include <QComboBox>
#include <QCompleter>
#include <QDoubleSpinBox>
#include <QFontComboBox>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QSignalBlocker>
#include <QTextDocument>
#include <QTextEdit>
#include <QToolButton>
#include <QVBoxLayout>

void pdfEditApplyPlainTextStyle(QTextEdit *editor, const QFont &font, const QColor &color)
{
    if (!editor) {
        return;
    }
    // Defaults style the entire plain-text document without adding formatting undo commands.
    editor->setFont(font);
    editor->document()->setDefaultFont(font);
    QPalette palette = editor->palette();
    palette.setColor(QPalette::Text, color);
    editor->setPalette(palette);
}

bool pdfEditFocusIsInTextSession(const QWidget *focus, const QWidget *editor, const QWidget *panel)
{
    return focus && ((editor && (focus == editor || editor->isAncestorOf(focus))) || (panel && (focus == panel || panel->isAncestorOf(focus))));
}

PdfTextFormatPanel::PdfTextFormatPanel(QWidget *parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("pdfEditTextFormatPanel"));
    setFrameShape(QFrame::StyledPanel);
    setAutoFillBackground(true);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 18, 16, 16);
    layout->setSpacing(10);
    auto *title = new QLabel(i18n("Texto"), this);
    QFont heading = title->font();
    heading.setBold(true);
    heading.setPointSizeF(heading.pointSizeF() + 2);
    title->setFont(heading);
    layout->addWidget(title);
    auto *scope = new QLabel(i18n("Formatação da caixa inteira"), this);
    scope->setWordWrap(true);
    layout->addWidget(scope);
    layout->addSpacing(8);
    auto labelFor = [&](const QString &text, QWidget *control) {
        auto *label = new QLabel(text, this);
        label->setBuddy(control);
        layout->addWidget(label);
        layout->addWidget(control);
    };
    m_family = new QFontComboBox(this);
    m_family->setObjectName(QStringLiteral("textFontFamily"));
    m_family->setInsertPolicy(QComboBox::NoInsert);
    m_family->setMaxVisibleItems(14);
    m_family->setMinimumContentsLength(18);
    m_family->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_family->setToolTip(i18n("Pesquisar entre as fontes instaladas no sistema"));
    m_family->lineEdit()->setPlaceholderText(i18n("Pesquisar fonte…"));
    if (auto *completer = m_family->completer()) {
        completer->setCompletionMode(QCompleter::PopupCompletion);
        completer->setFilterMode(Qt::MatchContains);
        completer->setCaseSensitivity(Qt::CaseInsensitive);
    }
    labelFor(i18n("&Fonte"), m_family);
    m_variant = new QComboBox(this);
    m_variant->setObjectName(QStringLiteral("textFontStyle"));
    labelFor(i18n("&Variante"), m_variant);
    m_size = new QDoubleSpinBox(this);
    m_size->setObjectName(QStringLiteral("textFontSize"));
    m_size->setRange(.5, 512);
    m_size->setDecimals(1);
    m_size->setSingleStep(.5);
    m_size->setSuffix(i18n(" pt"));
    m_size->setKeyboardTracking(false);
    labelFor(i18n("&Tamanho"), m_size);
    auto *buttons = new QHBoxLayout;
    auto toggle = [&](const QString &text, const QString &name, const QString &tip) {
        auto *button = new QToolButton(this);
        button->setText(text);
        button->setObjectName(name);
        button->setCheckable(true);
        button->setToolTip(tip);
        button->setAccessibleName(tip);
        button->setFocusPolicy(Qt::NoFocus);
        button->setMinimumSize(36, 32);
        buttons->addWidget(button);
        return button;
    };
    m_bold = toggle(QStringLiteral("B"), QStringLiteral("textBold"), i18n("Negrito (Ctrl+B)"));
    m_italic = toggle(QStringLiteral("I"), QStringLiteral("textItalic"), i18n("Itálico (Ctrl+I)"));
    m_underline = toggle(QStringLiteral("U"), QStringLiteral("textUnderline"), i18n("Sublinhado (Ctrl+U)"));
    m_strike = toggle(QStringLiteral("S"), QStringLiteral("textStrike"), i18n("Tachado"));
    buttons->addStretch();
    layout->addLayout(buttons);
    m_color = new QToolButton(this);
    m_color->setObjectName(QStringLiteral("textColor"));
    m_color->setText(i18n("Cor do texto…"));
    m_color->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_color->setFocusPolicy(Qt::NoFocus);
    layout->addWidget(m_color);
    m_sample = new QLabel(QStringLiteral("Aa Bb Cc — 0123"), this);
    m_sample->setMinimumHeight(54);
    m_sample->setAlignment(Qt::AlignCenter);
    layout->addWidget(m_sample);
    m_fit = new QToolButton(this);
    m_fit->setObjectName(QStringLiteral("textFitBox"));
    m_fit->setText(i18n("Ajustar caixa ao texto"));
    m_fit->setToolTip(i18n("Ajustar a altura da caixa para acomodar o conteúdo"));
    m_fit->setFocusPolicy(Qt::NoFocus);
    m_fit->setMinimumHeight(32);
    layout->addWidget(m_fit);
    m_status = new QLabel(this);
    m_status->setWordWrap(true);
    m_status->setMinimumHeight(44);
    layout->addWidget(m_status);
    layout->addStretch();
    auto *hint = new QLabel(i18n("Ctrl+Enter: concluir edição\nEsc: cancelar o texto digitado"), this);
    hint->setWordWrap(true);
    layout->addWidget(hint);
    connect(m_family, QOverload<int>::of(&QComboBox::activated), this, [this] { commitFamily(); });
    connect(m_family->lineEdit(), &QLineEdit::editingFinished, this, &PdfTextFormatPanel::commitFamily);
    connect(m_variant, QOverload<int>::of(&QComboBox::activated), this, [this] {
        if (m_updating)
            return;
        m_style.fontStyleName = m_variant->currentText();
        const QFont font = QFontDatabase::font(m_style.fontFamily, m_style.fontStyleName, 12);
        m_style.fontWeight = font.weight();
        m_style.fontItalic = font.italic();
        refreshControls();
        Q_EMIT formatChanged();
    });
    connect(m_size, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double value) {
        if (m_updating || m_style.fontSize == value)
            return;
        m_style.fontSize = value;
        refreshControls();
        Q_EMIT formatChanged();
    });
    connect(m_bold, &QToolButton::clicked, this, [this](bool checked) {
        m_style.fontWeight = checked ? QFont::Bold : QFont::Normal;
        m_style.fontStyleName.clear();
        refreshControls();
        Q_EMIT formatChanged();
    });
    connect(m_italic, &QToolButton::clicked, this, [this](bool checked) {
        m_style.fontItalic = checked;
        m_style.fontStyleName.clear();
        refreshControls();
        Q_EMIT formatChanged();
    });
    connect(m_underline, &QToolButton::clicked, this, [this](bool checked) {
        m_style.fontUnderline = checked;
        refreshControls();
        Q_EMIT formatChanged();
    });
    connect(m_strike, &QToolButton::clicked, this, [this](bool checked) {
        m_style.fontStrikeOut = checked;
        refreshControls();
        Q_EMIT formatChanged();
    });
    connect(m_color, &QToolButton::clicked, this, [this] {
        const QColor color = QColorDialog::getColor(m_style.strokeColor, this, i18n("Cor do texto"));
        if (!color.isValid() || color == m_style.strokeColor)
            return;
        m_style.strokeColor = color;
        refreshControls();
        Q_EMIT formatChanged();
    });
    connect(m_fit, &QToolButton::clicked, this, &PdfTextFormatPanel::fitRequested);
    refreshControls();
    setOverflow(false);
}

PdfTextFormatPanel::~PdfTextFormatPanel()
{
    // Focused child editors can emit editingFinished while QWidget tears down.
    // Disconnect before the derived type and its state cease to exist.
    for (QObject *child : findChildren<QObject *>())
        child->disconnect(this);
}

void PdfTextFormatPanel::commitFamily()
{
    if (m_updating)
        return;
    const QString family = m_family->currentText().trimmed();
    if (family == m_style.fontFamily)
        return;
    const QStringList families = QFontDatabase::families();
    if (!families.contains(family, Qt::CaseInsensitive)) {
        m_family->setEditText(m_style.fontFamily);
        return;
    }
    for (const QString &installed : families) {
        if (installed.compare(family, Qt::CaseInsensitive) == 0) {
            m_style.fontFamily = installed;
            break;
        }
    }
    m_style.fontStyleName.clear();
    refreshStyles();
    refreshControls();
    Q_EMIT formatChanged();
}

void PdfTextFormatPanel::refreshStyles()
{
    const QSignalBlocker blocker(m_variant);
    m_variant->clear();
    m_variant->addItems(QFontDatabase::styles(m_style.fontFamily));
}

void PdfTextFormatPanel::refreshControls()
{
    m_updating = true;
    const QSignalBlocker familyBlocker(m_family), sizeBlocker(m_size);
    if (!m_family->hasFocus() && !m_family->lineEdit()->hasFocus()) {
        m_family->setCurrentFont(QFont(m_style.fontFamily));
        m_family->setEditText(m_style.fontFamily);
    }
    if (m_variant->property("family").toString() != m_style.fontFamily) {
        refreshStyles();
        m_variant->setProperty("family", m_style.fontFamily);
    }
    const int variant = m_variant->findText(m_style.fontStyleName);
    m_variant->setCurrentIndex(variant);
    m_variant->setPlaceholderText(i18n("Estilo personalizado"));
    if (!m_size->hasFocus())
        m_size->setValue(m_style.fontSize);
    m_bold->setChecked(m_style.fontWeight >= QFont::Bold);
    m_italic->setChecked(m_style.fontItalic);
    m_underline->setChecked(m_style.fontUnderline);
    m_strike->setChecked(m_style.fontStrikeOut);
    QFont font(m_style.fontFamily);
    font.setWeight(static_cast<QFont::Weight>(m_style.fontWeight));
    font.setItalic(m_style.fontItalic);
    if (!m_style.fontStyleName.isEmpty())
        font.setStyleName(m_style.fontStyleName);
    font.setPointSizeF(18);
    font.setUnderline(m_style.fontUnderline);
    font.setStrikeOut(m_style.fontStrikeOut);
    m_sample->setFont(font);
    QPalette palette = m_sample->palette();
    palette.setColor(QPalette::WindowText, m_style.strokeColor);
    m_sample->setPalette(palette);
    m_sample->setStyleSheet(QStringLiteral("background: white; color: %1; border: 1px solid palette(mid); border-radius: 3px; padding: 6px;").arg(m_style.strokeColor.name(QColor::HexRgb)));
    QPixmap chip(18, 18);
    chip.fill(m_style.strokeColor);
    m_color->setIcon(QIcon(chip));
    m_updating = false;
}

void PdfTextFormatPanel::setTextStyle(const PdfEditItem &style)
{
    m_style = style;
    refreshControls();
}
PdfEditItem PdfTextFormatPanel::textStyle() const
{
    return m_style;
}
void PdfTextFormatPanel::setOverflow(bool overflow)
{
    m_status->setText(overflow ? i18n("O texto excede a caixa. Aumente a altura ou reduza o tamanho da fonte antes de salvar.") : i18n("Fonte e tamanho serão gravados ao salvar."));
    m_fit->setEnabled(true);
}
void PdfTextFormatPanel::toggleBold()
{
    m_bold->click();
}
void PdfTextFormatPanel::toggleItalic()
{
    m_italic->click();
}
void PdfTextFormatPanel::toggleUnderline()
{
    m_underline->click();
}
