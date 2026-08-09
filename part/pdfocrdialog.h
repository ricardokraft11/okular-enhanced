/*
    SPDX-FileCopyrightText: 2026 Ricardo CSC

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef OKULAR_PDFOCRDIALOG_H
#define OKULAR_PDFOCRDIALOG_H

#include <QDialog>
#include <QProcess>
#include <QStringList>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QRadioButton;
class QSpinBox;

class PdfOcrDialog : public QDialog
{
    Q_OBJECT
public:
    explicit PdfOcrDialog(const QString &inputPdfPath, int currentPage, int totalPages, QWidget *parent = nullptr);
    ~PdfOcrDialog() override;

private Q_SLOTS:
    void slotBrowseOutput();
    void slotRecognize();
    void slotProcessFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void slotPageRangeChanged();

private:
    QString helperPath() const;
    QStringList loadLanguages();
    QString resolveLanguageString() const;
    QString resolvePagesString() const;
    void setBusy(bool busy, const QString &statusText = {});
    void offerOpenOutput(const QString &outputPath);

    QString m_inputPdfPath;
    int m_currentPage;
    int m_totalPages;

    QLineEdit *m_outputEdit = nullptr;
    QPushButton *m_browseButton = nullptr;
    QRadioButton *m_radioCurrent = nullptr;
    QRadioButton *m_radioAll = nullptr;
    QRadioButton *m_radioRange = nullptr;
    QLineEdit *m_rangeEdit = nullptr;
    QListWidget *m_languageList = nullptr;
    QCheckBox *m_deskew = nullptr;
    QCheckBox *m_clean = nullptr;
    QComboBox *m_existingTextMode = nullptr;
    QSpinBox *m_optimize = nullptr;
    QComboBox *m_outputType = nullptr;
    QPushButton *m_recognizeButton = nullptr;
    QPushButton *m_cancelButton = nullptr;
    QLabel *m_statusLabel = nullptr;
    QProcess *m_process = nullptr;
    QString m_pendingOutputPath;
};

#endif
