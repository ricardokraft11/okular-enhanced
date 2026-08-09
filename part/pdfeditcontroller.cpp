/*
    SPDX-FileCopyrightText: 2026 Ricardo Kraft

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "pdfeditcontroller.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryFile>

namespace
{
QString structuredHelperMessage(const QString &text)
{
    const QByteArray payload = text.trimmed().toUtf8();
    if (payload.isEmpty()) {
        return {};
    }

    const QJsonDocument document = QJsonDocument::fromJson(payload);
    if (!document.isObject()) {
        return text.trimmed();
    }

    const QJsonObject object = document.object();
    const QString error = object.value(QStringLiteral("error")).toString();
    if (!error.isEmpty()) {
        return error;
    }
    const QString message = object.value(QStringLiteral("message")).toString();
    if (!message.isEmpty()) {
        return message;
    }
    return text.trimmed();
}

bool structuredHelperOutputIsFailure(const QString &text, QString *message)
{
    const QByteArray payload = text.trimmed().toUtf8();
    if (payload.isEmpty()) {
        return false;
    }

    const QJsonDocument document = QJsonDocument::fromJson(payload);
    if (!document.isObject()) {
        return false;
    }

    const QJsonObject object = document.object();
    if (!object.contains(QStringLiteral("ok")) || object.value(QStringLiteral("ok")).toBool(true)) {
        return false;
    }

    if (message) {
        *message = structuredHelperMessage(text);
    }
    return true;
}
}

QString PdfEditController::helperPath() const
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

bool PdfEditController::applyOperations(const QString &pdfPath, const QJsonObject &operations, QString *errorText) const
{
    const QString helper = helperPath();
    if (helper.isEmpty()) {
        if (errorText) {
            *errorText = QStringLiteral("Helper okular-pdf-edit nao encontrado.");
        }
        return false;
    }

    QTemporaryFile operationsFile(QDir::tempPath() + QStringLiteral("/okular-pdf-edit-XXXXXX.json"));
    if (!operationsFile.open()) {
        if (errorText) {
            *errorText = QStringLiteral("Nao foi possivel criar o arquivo temporario de operacoes.");
        }
        return false;
    }

    const QByteArray payload = QJsonDocument(operations).toJson(QJsonDocument::Compact);
    if (operationsFile.write(payload) != payload.size()) {
        if (errorText) {
            *errorText = QStringLiteral("Nao foi possivel gravar o arquivo temporario de operacoes.");
        }
        return false;
    }
    operationsFile.flush();
    operationsFile.close();

    QProcess process;
    process.setProgram(helper);
    process.setArguments(QStringList {QStringLiteral("apply"), pdfPath, QStringLiteral("--operations"), operationsFile.fileName()});
    process.start();
    if (!process.waitForFinished(120000)) {
        process.kill();
        process.waitForFinished();
        if (errorText) {
            *errorText = QStringLiteral("A edicao do PDF demorou demais e foi interrompida.");
        }
        return false;
    }

    const QString stdoutText = QString::fromUtf8(process.readAllStandardOutput()).trimmed();
    const QString stderrText = QString::fromUtf8(process.readAllStandardError()).trimmed();
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        if (errorText) {
            const QString helperText = stderrText.isEmpty() ? stdoutText : stderrText;
            *errorText = structuredHelperMessage(helperText);
        }
        return false;
    }

    QString structuredError;
    if (structuredHelperOutputIsFailure(stdoutText, &structuredError) || structuredHelperOutputIsFailure(stderrText, &structuredError)) {
        if (errorText) {
            *errorText = structuredError;
        }
        return false;
    }

    if (errorText) {
        errorText->clear();
    }
    return true;
}

bool PdfEditController::apply(const QString &pdfPath, const QJsonObject &operations, QString *errorText) const
{
    return applyOperations(pdfPath, operations, errorText);
}

bool PdfEditController::inspectPage(const QString &pdfPath, int pageNumber, QJsonObject *result, QString *errorText) const
{
    const QString helper = helperPath();
    if (helper.isEmpty()) {
        if (errorText) {
            *errorText = QStringLiteral("Helper okular-pdf-edit nao encontrado.");
        }
        return false;
    }
    if (pageNumber < 1) {
        if (errorText) {
            *errorText = QStringLiteral("Pagina invalida para inspecao.");
        }
        return false;
    }

    QProcess process;
    process.setProgram(helper);
    process.setArguments(QStringList {QStringLiteral("inspect-page"), pdfPath, QStringLiteral("--page"), QString::number(pageNumber)});
    process.start();
    if (!process.waitForFinished(60000)) {
        process.kill();
        process.waitForFinished();
        if (errorText) {
            *errorText = QStringLiteral("A inspecao do PDF demorou demais e foi interrompida.");
        }
        return false;
    }

    const QString stdoutText = QString::fromUtf8(process.readAllStandardOutput()).trimmed();
    const QString stderrText = QString::fromUtf8(process.readAllStandardError()).trimmed();
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        if (errorText) {
            const QString helperText = stderrText.isEmpty() ? stdoutText : stderrText;
            *errorText = structuredHelperMessage(helperText);
        }
        return false;
    }

    QString structuredError;
    if (structuredHelperOutputIsFailure(stdoutText, &structuredError) || structuredHelperOutputIsFailure(stderrText, &structuredError)) {
        if (errorText) {
            *errorText = structuredError;
        }
        return false;
    }

    const QJsonDocument document = QJsonDocument::fromJson(stdoutText.toUtf8());
    if (!document.isObject()) {
        if (errorText) {
            *errorText = stdoutText.isEmpty() ? QStringLiteral("Helper okular-pdf-edit nao retornou JSON de inspecao.") : stdoutText;
        }
        return false;
    }

    const QJsonObject object = document.object();
    if (!object.value(QStringLiteral("ok")).toBool(false)) {
        if (errorText) {
            *errorText = structuredHelperMessage(stdoutText);
        }
        return false;
    }

    if (result) {
        *result = object;
    }
    if (errorText) {
        errorText->clear();
    }
    return true;
}

bool PdfEditController::helperInfo(QJsonObject *result, QString *errorText) const
{
    const QString helper = helperPath();
    if (helper.isEmpty()) {
        if (errorText) {
            *errorText = QStringLiteral("Helper okular-pdf-edit nao encontrado.");
        }
        return false;
    }

    QProcess process;
    process.setProgram(helper);
    process.setArguments(QStringList {QStringLiteral("info")});
    process.start();
    if (!process.waitForFinished(15000)) {
        process.kill();
        process.waitForFinished();
        if (errorText) {
            *errorText = QStringLiteral("A consulta de diagnostico do helper demorou demais e foi interrompida.");
        }
        return false;
    }

    const QString stdoutText = QString::fromUtf8(process.readAllStandardOutput()).trimmed();
    const QString stderrText = QString::fromUtf8(process.readAllStandardError()).trimmed();
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        if (errorText) {
            const QString helperText = stderrText.isEmpty() ? stdoutText : stderrText;
            *errorText = structuredHelperMessage(helperText);
        }
        return false;
    }

    QString structuredError;
    if (structuredHelperOutputIsFailure(stdoutText, &structuredError) || structuredHelperOutputIsFailure(stderrText, &structuredError)) {
        if (errorText) {
            *errorText = structuredError;
        }
        return false;
    }

    const QJsonDocument document = QJsonDocument::fromJson(stdoutText.toUtf8());
    if (!document.isObject()) {
        if (errorText) {
            *errorText = stdoutText.isEmpty() ? QStringLiteral("Helper okular-pdf-edit nao retornou JSON de diagnostico.") : stdoutText;
        }
        return false;
    }

    const QJsonObject object = document.object();
    if (!object.value(QStringLiteral("ok")).toBool(false)) {
        if (errorText) {
            *errorText = structuredHelperMessage(stdoutText);
        }
        return false;
    }

    if (result) {
        *result = object;
    }
    if (errorText) {
        errorText->clear();
    }
    return true;
}
