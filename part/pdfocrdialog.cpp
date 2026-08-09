/*
    SPDX-FileCopyrightText: 2026 Ricardo CSC

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "pdfocrdialog.h"

#include <KLocalizedString>

#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QStandardPaths>
#include <QUrl>
#include <QVBoxLayout>

namespace
{
const int kRecognizeTimeoutMs = 30 * 60 * 1000; // 30 minutes — large books take a while.

QString defaultOutputFor(const QString &inputPath)
{
    if (inputPath.isEmpty()) {
        return {};
    }
    QFileInfo info(inputPath);
    return info.absolutePath() + QStringLiteral("/") + info.completeBaseName() + QStringLiteral("-ocr.pdf");
}
}

PdfOcrDialog::PdfOcrDialog(const QString &inputPdfPath, int currentPage, int totalPages, QWidget *parent)
    : QDialog(parent)
    , m_inputPdfPath(inputPdfPath)
    , m_currentPage(currentPage > 0 ? currentPage : 1)
    , m_totalPages(totalPages > 0 ? totalPages : 1)
{
    setWindowTitle(i18n("Reconhecer texto (OCR)"));
    setModal(true);

    auto *root = new QVBoxLayout(this);

    auto *infoLabel = new QLabel(i18n("OCR roda em uma cópia do PDF. O original nunca é sobrescrito."), this);
    infoLabel->setWordWrap(true);
    root->addWidget(infoLabel);

    auto *rangeBox = new QGroupBox(i18n("Páginas"), this);
    auto *rangeLayout = new QVBoxLayout(rangeBox);
    m_radioCurrent = new QRadioButton(i18n("Página atual (%1)", m_currentPage), rangeBox);
    m_radioAll = new QRadioButton(i18n("Todas as páginas (1–%1)", m_totalPages), rangeBox);
    m_radioRange = new QRadioButton(i18n("Intervalo:"), rangeBox);
    m_rangeEdit = new QLineEdit(rangeBox);
    m_rangeEdit->setPlaceholderText(i18n("ex: 1-10, 12, 20-25"));
    m_rangeEdit->setEnabled(false);
    auto *rangeRow = new QHBoxLayout;
    rangeRow->addWidget(m_radioRange);
    rangeRow->addWidget(m_rangeEdit, 1);
    m_radioAll->setChecked(true);
    rangeLayout->addWidget(m_radioCurrent);
    rangeLayout->addWidget(m_radioAll);
    rangeLayout->addLayout(rangeRow);
    root->addWidget(rangeBox);

    connect(m_radioCurrent, &QRadioButton::toggled, this, &PdfOcrDialog::slotPageRangeChanged);
    connect(m_radioAll, &QRadioButton::toggled, this, &PdfOcrDialog::slotPageRangeChanged);
    connect(m_radioRange, &QRadioButton::toggled, this, &PdfOcrDialog::slotPageRangeChanged);

    auto *langBox = new QGroupBox(i18n("Idiomas"), this);
    auto *langLayout = new QVBoxLayout(langBox);
    auto *langHint = new QLabel(i18n("Selecione um ou mais idiomas presentes no documento."), langBox);
    langHint->setWordWrap(true);
    langLayout->addWidget(langHint);
    m_languageList = new QListWidget(langBox);
    m_languageList->setSelectionMode(QAbstractItemView::NoSelection);
    m_languageList->setMinimumHeight(140);
    langLayout->addWidget(m_languageList);
    root->addWidget(langBox);

    auto *settingsBox = new QGroupBox(i18n("Opções"), this);
    auto *settingsForm = new QFormLayout(settingsBox);

    m_deskew = new QCheckBox(i18n("Endireitar páginas (deskew)"), settingsBox);
    m_deskew->setChecked(true);
    settingsForm->addRow(QString(), m_deskew);

    m_clean = new QCheckBox(i18n("Limpar ruído antes do OCR (clean)"), settingsBox);
    m_clean->setChecked(true);
    settingsForm->addRow(QString(), m_clean);

    m_existingTextMode = new QComboBox(settingsBox);
    m_existingTextMode->addItem(i18n("Pular páginas que já têm texto (padrão)"), QStringLiteral("skip"));
    m_existingTextMode->addItem(i18n("Forçar OCR mesmo onde já há texto"), QStringLiteral("force"));
    m_existingTextMode->addItem(i18n("Falhar se houver texto pré-existente"), QStringLiteral("default"));
    settingsForm->addRow(i18n("Texto pré-existente:"), m_existingTextMode);

    m_optimize = new QSpinBox(settingsBox);
    m_optimize->setRange(0, 3);
    m_optimize->setValue(1);
    m_optimize->setToolTip(i18n("0 = sem otimização; 3 = máxima compressão (mais lento)"));
    settingsForm->addRow(i18n("Otimização:"), m_optimize);

    m_outputType = new QComboBox(settingsBox);
    m_outputType->addItem(i18n("PDF padrão"), QStringLiteral("pdf"));
    m_outputType->addItem(i18n("PDF/A (arquivamento)"), QStringLiteral("pdfa"));
    settingsForm->addRow(i18n("Tipo de saída:"), m_outputType);

    root->addWidget(settingsBox);

    auto *outputRow = new QHBoxLayout;
    outputRow->addWidget(new QLabel(i18n("Salvar como:"), this));
    m_outputEdit = new QLineEdit(defaultOutputFor(m_inputPdfPath), this);
    outputRow->addWidget(m_outputEdit, 1);
    m_browseButton = new QPushButton(i18n("Procurar…"), this);
    outputRow->addWidget(m_browseButton);
    root->addLayout(outputRow);
    connect(m_browseButton, &QPushButton::clicked, this, &PdfOcrDialog::slotBrowseOutput);

    m_statusLabel = new QLabel(this);
    m_statusLabel->setWordWrap(true);
    root->addWidget(m_statusLabel);

    auto *buttons = new QDialogButtonBox(this);
    m_recognizeButton = buttons->addButton(i18n("Reconhecer"), QDialogButtonBox::AcceptRole);
    m_cancelButton = buttons->addButton(QDialogButtonBox::Cancel);
    root->addWidget(buttons);
    connect(m_recognizeButton, &QPushButton::clicked, this, &PdfOcrDialog::slotRecognize);
    connect(m_cancelButton, &QPushButton::clicked, this, &PdfOcrDialog::reject);

    const QStringList available = loadLanguages();
    if (available.isEmpty()) {
        m_statusLabel->setText(i18n("Tesseract não encontrou idiomas instalados; OCR indisponível. Instale pacotes tesseract-data-* (ex: grc, lat, por)."));
        m_recognizeButton->setEnabled(false);
    } else {
        const QStringList preferred {QStringLiteral("por"), QStringLiteral("eng")};
        for (const QString &code : available) {
            if (code == QLatin1String("osd")) {
                continue; // not a real language; orientation/script detection only
            }
            auto *item = new QListWidgetItem(code, m_languageList);
            item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
            item->setCheckState(preferred.contains(code) ? Qt::Checked : Qt::Unchecked);
        }
    }
}

PdfOcrDialog::~PdfOcrDialog() = default;

QString PdfOcrDialog::helperPath() const
{
    QString helper = QStandardPaths::findExecutable(QStringLiteral("okular-pdf-edit"));
    if (!helper.isEmpty()) {
        return helper;
    }
    const QString home = QStandardPaths::writableLocation(QStandardPaths::HomeLocation);
    const QStringList candidates {
        home + QStringLiteral("/.local/bin/okular-pdf-edit"),
        home + QStringLiteral("/.local/share/okular-ai/okular-pdf-edit"),
        home + QStringLiteral("/okular/tools/okular-pdf-edit"),
    };
    for (const QString &candidate : candidates) {
        if (QFileInfo(candidate).isExecutable()) {
            return candidate;
        }
    }
    return {};
}

QStringList PdfOcrDialog::loadLanguages()
{
    const QString helper = helperPath();
    if (helper.isEmpty()) {
        return {};
    }
    QProcess process;
    process.setProgram(helper);
    process.setArguments(QStringList {QStringLiteral("list-ocr-languages")});
    process.start();
    if (!process.waitForFinished(15000)) {
        process.kill();
        process.waitForFinished();
        return {};
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        return {};
    }
    const QByteArray stdoutBytes = process.readAllStandardOutput();
    const QJsonDocument doc = QJsonDocument::fromJson(stdoutBytes);
    if (!doc.isObject()) {
        return {};
    }
    const QJsonObject obj = doc.object();
    if (!obj.value(QStringLiteral("ok")).toBool(false)) {
        return {};
    }
    QStringList result;
    for (const QJsonValue &value : obj.value(QStringLiteral("languages")).toArray()) {
        const QString code = value.toString();
        if (!code.isEmpty()) {
            result.append(code);
        }
    }
    return result;
}

QString PdfOcrDialog::resolveLanguageString() const
{
    QStringList chosen;
    for (int i = 0; i < m_languageList->count(); ++i) {
        QListWidgetItem *item = m_languageList->item(i);
        if (item->checkState() == Qt::Checked) {
            chosen.append(item->text());
        }
    }
    return chosen.join(QLatin1Char('+'));
}

QString PdfOcrDialog::resolvePagesString() const
{
    if (m_radioCurrent->isChecked()) {
        return QString::number(m_currentPage);
    }
    if (m_radioRange->isChecked()) {
        return m_rangeEdit->text().trimmed();
    }
    return {};
}

void PdfOcrDialog::slotPageRangeChanged()
{
    m_rangeEdit->setEnabled(m_radioRange->isChecked());
}

void PdfOcrDialog::slotBrowseOutput()
{
    const QString suggested = m_outputEdit->text().trimmed().isEmpty() ? defaultOutputFor(m_inputPdfPath) : m_outputEdit->text();
    const QString chosen = QFileDialog::getSaveFileName(this, i18n("Salvar PDF reconhecido como"), suggested, i18n("PDF (*.pdf)"));
    if (!chosen.isEmpty()) {
        m_outputEdit->setText(chosen);
    }
}

void PdfOcrDialog::setBusy(bool busy, const QString &statusText)
{
    m_recognizeButton->setEnabled(!busy);
    m_cancelButton->setEnabled(true);
    m_browseButton->setEnabled(!busy);
    m_outputEdit->setEnabled(!busy);
    m_languageList->setEnabled(!busy);
    m_radioCurrent->setEnabled(!busy);
    m_radioAll->setEnabled(!busy);
    m_radioRange->setEnabled(!busy);
    m_rangeEdit->setEnabled(!busy && m_radioRange->isChecked());
    m_deskew->setEnabled(!busy);
    m_clean->setEnabled(!busy);
    m_existingTextMode->setEnabled(!busy);
    m_optimize->setEnabled(!busy);
    m_outputType->setEnabled(!busy);
    if (!statusText.isEmpty()) {
        m_statusLabel->setText(statusText);
    }
}

void PdfOcrDialog::slotRecognize()
{
    const QString helper = helperPath();
    if (helper.isEmpty()) {
        QMessageBox::warning(this, windowTitle(), i18n("Helper okular-pdf-edit não encontrado."));
        return;
    }
    if (m_inputPdfPath.isEmpty() || !QFileInfo::exists(m_inputPdfPath)) {
        QMessageBox::warning(this, windowTitle(), i18n("PDF de entrada inválido."));
        return;
    }
    const QString output = m_outputEdit->text().trimmed();
    if (output.isEmpty()) {
        QMessageBox::warning(this, windowTitle(), i18n("Escolha um caminho de saída."));
        return;
    }
    if (QFileInfo(output).absoluteFilePath() == QFileInfo(m_inputPdfPath).absoluteFilePath()) {
        QMessageBox::warning(this, windowTitle(), i18n("O caminho de saída deve ser diferente do PDF original."));
        return;
    }
    const QString languages = resolveLanguageString();
    if (languages.isEmpty()) {
        QMessageBox::warning(this, windowTitle(), i18n("Selecione pelo menos um idioma."));
        return;
    }
    if (m_radioRange->isChecked() && m_rangeEdit->text().trimmed().isEmpty()) {
        QMessageBox::warning(this, windowTitle(), i18n("Informe o intervalo de páginas (ex: 1-10, 12)."));
        return;
    }

    QStringList args {
        QStringLiteral("recognize-text"),
        QStringLiteral("--input"), m_inputPdfPath,
        QStringLiteral("--output"), output,
        QStringLiteral("--lang"), languages,
        QStringLiteral("--optimize"), QString::number(m_optimize->value()),
        QStringLiteral("--output-type"), m_outputType->currentData().toString(),
    };
    const QString pages = resolvePagesString();
    if (!pages.isEmpty()) {
        args << QStringLiteral("--pages") << pages;
    }
    if (!m_deskew->isChecked()) {
        args << QStringLiteral("--no-deskew");
    }
    if (!m_clean->isChecked()) {
        args << QStringLiteral("--no-clean");
    }
    const QString textMode = m_existingTextMode->currentData().toString();
    if (textMode == QLatin1String("force")) {
        args << QStringLiteral("--force-ocr");
    } else if (textMode == QLatin1String("skip")) {
        args << QStringLiteral("--skip-text");
    }

    if (m_process) {
        m_process->deleteLater();
    }
    m_pendingOutputPath = output;
    m_process = new QProcess(this);
    m_process->setProgram(helper);
    m_process->setArguments(args);
    connect(m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, &PdfOcrDialog::slotProcessFinished);
    setBusy(true, i18n("Processando OCR — pode levar minutos para documentos longos…"));
    m_process->start();
}

void PdfOcrDialog::slotProcessFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
    const QByteArray stdoutBytes = m_process ? m_process->readAllStandardOutput() : QByteArray();
    const QByteArray stderrBytes = m_process ? m_process->readAllStandardError() : QByteArray();

    if (exitStatus != QProcess::NormalExit || exitCode != 0) {
        const QString detail = QString::fromUtf8(stderrBytes.isEmpty() ? stdoutBytes : stderrBytes).trimmed();
        setBusy(false, i18n("Falha no OCR (código %1).", exitCode));
        QMessageBox::critical(this, windowTitle(), i18n("ocrmypdf falhou:\n%1", detail));
        return;
    }

    const QJsonDocument doc = QJsonDocument::fromJson(stdoutBytes);
    if (!doc.isObject() || !doc.object().value(QStringLiteral("ok")).toBool(false)) {
        const QString detail = QString::fromUtf8(stdoutBytes).trimmed();
        setBusy(false, i18n("Resposta inesperada do helper."));
        QMessageBox::critical(this, windowTitle(), i18n("Helper retornou erro:\n%1", detail));
        return;
    }

    const QString outputPath = doc.object().value(QStringLiteral("output")).toString();
    setBusy(false, i18n("OCR concluído. Saída: %1", outputPath));
    offerOpenOutput(outputPath);
}

void PdfOcrDialog::offerOpenOutput(const QString &outputPath)
{
    QMessageBox box(this);
    box.setWindowTitle(windowTitle());
    box.setIcon(QMessageBox::Information);
    box.setText(i18n("PDF reconhecido salvo em:\n%1", outputPath));
    box.setInformativeText(i18n("Deseja abrir o arquivo agora?"));
    QPushButton *openButton = box.addButton(i18n("Abrir"), QMessageBox::AcceptRole);
    box.addButton(QMessageBox::Close);
    box.exec();
    if (box.clickedButton() == openButton) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(outputPath));
    }
    accept();
}
