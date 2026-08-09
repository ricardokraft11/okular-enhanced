/*
    SPDX-FileCopyrightText: 2026 Ricardo CSC

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef OKULAR_AICONFIGDIALOG_H
#define OKULAR_AICONFIGDIALOG_H

#include <QDialog>
#include <QMap>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLineEdit;
class QPushButton;
class QSpinBox;

class AiConfigDialog : public QDialog
{
public:
    explicit AiConfigDialog(QWidget *parent = nullptr);

protected:
    void accept() override;

private:
    struct ProviderWidgets {
        QCheckBox *enabled = nullptr;
        QLineEdit *model = nullptr;
        QLineEdit *apiKey = nullptr;
        QCheckBox *removeKey = nullptr;
    };

    void loadSettings();
    bool saveSettings();
    void addProviderTab(const QString &providerId, const QString &providerName, const QString &modelPlaceholder);
    void setComboToData(QComboBox *combo, const QString &value);

    QComboBox *m_contextMode = nullptr;
    QSpinBox *m_maxInputTokens = nullptr;
    QSpinBox *m_maxOutputTokens = nullptr;
    QDoubleSpinBox *m_maxCostUsd = nullptr;
    QCheckBox *m_contextCacheEnabled = nullptr;
    QCheckBox *m_autoPurgeLocalAiData = nullptr;
    QSpinBox *m_localAiDataMaxAgeDays = nullptr;
    QSpinBox *m_localAiDataMaxSizeMiB = nullptr;
    QPushButton *m_clearContextCacheButton = nullptr;
    QMap<QString, ProviderWidgets> m_providerWidgets;
};

#endif
