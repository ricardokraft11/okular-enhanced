/*
    SPDX-FileCopyrightText: 2026 Ricardo Kraft

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "../part/pdfeditcontroller.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QProcessEnvironment>
#include <QTemporaryDir>
#include <QTest>
#include <QTextStream>

class PdfEditControllerTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void structuredHelperErrorIsReturnedAsHumanMessage();
    void structuredHelperFalseResultFailsEvenWithZeroExitCode();
    void structuredHelperSuccessIsAccepted();
    void editOriginalTextHelperErrorIsReturnedAsHumanMessage();
    void editOriginalShapeHelperErrorIsReturnedAsHumanMessage();
    void inspectPageReturnsStructuredJson();
    void inspectPageReturnsStructuredHelperErrors();
    void helperInfoReturnsStructuredJson();

private:
    static QString writeHelper(QTemporaryDir &dir, const QString &body);
};

QString PdfEditControllerTest::writeHelper(QTemporaryDir &dir, const QString &body)
{
    const QString helperPath = dir.path() + QStringLiteral("/okular-pdf-edit");
    QFile helper(helperPath);
    if (!helper.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return {};
    }
    QTextStream stream(&helper);
    stream << QStringLiteral("#!/bin/sh\n") << body << Qt::endl;
    helper.close();
    if (!QFile::setPermissions(helperPath, QFile::permissions(helperPath) | QFileDevice::ExeOwner | QFileDevice::ExeGroup | QFileDevice::ExeOther)) {
        return {};
    }
    return helperPath;
}

void PdfEditControllerTest::structuredHelperErrorIsReturnedAsHumanMessage()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString helperPath = writeHelper(dir, QStringLiteral("printf '%s\n' '{\"ok\":false,\"error\":\"falha estruturada\",\"errorType\":\"ValueError\"}' >&2\nexit 1"));
    QVERIFY(!helperPath.isEmpty());

    const QProcessEnvironment originalEnvironment = QProcessEnvironment::systemEnvironment();
    qputenv("PATH", QFile::encodeName(dir.path()));

    PdfEditController controller;
    QString errorText;
    const bool ok = controller.applyOperations(QStringLiteral("/tmp/fake.pdf"), QJsonObject{{QStringLiteral("version"), 1}, {QStringLiteral("operations"), QJsonArray()}}, &errorText);

    qputenv("PATH", originalEnvironment.value(QStringLiteral("PATH")).toUtf8());

    QVERIFY(!ok);
    QCOMPARE(errorText, QStringLiteral("falha estruturada"));
}

void PdfEditControllerTest::structuredHelperFalseResultFailsEvenWithZeroExitCode()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString helperPath = writeHelper(dir, QStringLiteral("printf '%s\n' '{\"ok\":false,\"message\":\"falha logica\"}'\nexit 0"));
    QVERIFY(!helperPath.isEmpty());

    const QProcessEnvironment originalEnvironment = QProcessEnvironment::systemEnvironment();
    qputenv("PATH", QFile::encodeName(dir.path()));

    PdfEditController controller;
    QString errorText;
    const bool ok = controller.applyOperations(QStringLiteral("/tmp/fake.pdf"), QJsonObject{{QStringLiteral("version"), 1}, {QStringLiteral("operations"), QJsonArray()}}, &errorText);

    qputenv("PATH", originalEnvironment.value(QStringLiteral("PATH")).toUtf8());

    QVERIFY(!ok);
    QCOMPARE(errorText, QStringLiteral("falha logica"));
}

void PdfEditControllerTest::structuredHelperSuccessIsAccepted()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString helperPath = writeHelper(dir, QStringLiteral("printf '%s\n' '{\"ok\":true,\"operations\":2}'\nexit 0"));
    QVERIFY(!helperPath.isEmpty());

    const QProcessEnvironment originalEnvironment = QProcessEnvironment::systemEnvironment();
    qputenv("PATH", QFile::encodeName(dir.path()));

    PdfEditController controller;
    QString errorText = QStringLiteral("old error");
    const bool ok = controller.applyOperations(QStringLiteral("/tmp/fake.pdf"), QJsonObject{{QStringLiteral("version"), 1}, {QStringLiteral("operations"), QJsonArray()}}, &errorText);

    qputenv("PATH", originalEnvironment.value(QStringLiteral("PATH")).toUtf8());

    QVERIFY(ok);
    QVERIFY(errorText.isEmpty());
}

void PdfEditControllerTest::editOriginalTextHelperErrorIsReturnedAsHumanMessage()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString helperPath = writeHelper(dir, QStringLiteral("printf '%s\n' '{\"ok\":false,\"error\":\"fonte original nao suportada\",\"errorType\":\"ValueError\"}' >&2\nexit 1"));
    QVERIFY(!helperPath.isEmpty());

    const QProcessEnvironment originalEnvironment = QProcessEnvironment::systemEnvironment();
    qputenv("PATH", QFile::encodeName(dir.path()));

    PdfEditController controller;
    QString errorText;
    const bool ok = controller.applyOperations(QStringLiteral("/tmp/fake.pdf"),
                                               QJsonObject{{QStringLiteral("version"), 1},
                                                           {QStringLiteral("operations"),
                                                            QJsonArray{QJsonObject{{QStringLiteral("type"), QStringLiteral("editOriginalText")},
                                                                                   {QStringLiteral("page"), 1},
                                                                                   {QStringLiteral("sourceOperationIndex"), 3},
                                                                                   {QStringLiteral("oldText"), QStringLiteral("old")},
                                                                                   {QStringLiteral("text"), QStringLiteral("new")}}}}},
                                               &errorText);

    qputenv("PATH", originalEnvironment.value(QStringLiteral("PATH")).toUtf8());

    QVERIFY(!ok);
    QCOMPARE(errorText, QStringLiteral("fonte original nao suportada"));
}

void PdfEditControllerTest::editOriginalShapeHelperErrorIsReturnedAsHumanMessage()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString helperPath = writeHelper(dir, QStringLiteral("printf '%s\n' '{\"ok\":false,\"error\":\"forma original divergente\",\"errorType\":\"ValueError\"}' >&2\nexit 1"));
    QVERIFY(!helperPath.isEmpty());

    const QProcessEnvironment originalEnvironment = QProcessEnvironment::systemEnvironment();
    qputenv("PATH", QFile::encodeName(dir.path()));

    PdfEditController controller;
    QString errorText;
    const bool ok = controller.applyOperations(QStringLiteral("/tmp/fake.pdf"),
                                               QJsonObject{{QStringLiteral("version"), 1},
                                                           {QStringLiteral("operations"),
                                                            QJsonArray{QJsonObject{{QStringLiteral("type"), QStringLiteral("editOriginalShape")},
                                                                                   {QStringLiteral("page"), 1},
                                                                                   {QStringLiteral("sourceOperationIndex"), 3},
                                                                                   {QStringLiteral("paintOperationIndex"), 4},
                                                                                   {QStringLiteral("shapeEditKind"), QStringLiteral("rectangleRe")},
                                                                                   {QStringLiteral("rect"), QJsonArray{0.1, 0.1, 0.3, 0.3}}}}}},
                                               &errorText);

    qputenv("PATH", originalEnvironment.value(QStringLiteral("PATH")).toUtf8());

    QVERIFY(!ok);
    QCOMPARE(errorText, QStringLiteral("forma original divergente"));
}

void PdfEditControllerTest::inspectPageReturnsStructuredJson()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString helperPath = writeHelper(dir,
                                           QStringLiteral("test \"$1\" = inspect-page || exit 2\n"
                                                          "test \"$3\" = --page || exit 3\n"
                                                          "test \"$4\" = 3 || exit 4\n"
                                                          "printf '%s\n' '{\"ok\":true,\"version\":1,\"page\":3,\"objects\":[{\"type\":\"text\",\"text\":\"inspecionado\"}],\"warnings\":[]}'\n"
                                                          "exit 0"));
    QVERIFY(!helperPath.isEmpty());

    const QProcessEnvironment originalEnvironment = QProcessEnvironment::systemEnvironment();
    qputenv("PATH", QFile::encodeName(dir.path()));

    PdfEditController controller;
    QJsonObject result;
    QString errorText = QStringLiteral("old error");
    const bool ok = controller.inspectPage(QStringLiteral("/tmp/fake.pdf"), 3, &result, &errorText);

    qputenv("PATH", originalEnvironment.value(QStringLiteral("PATH")).toUtf8());

    QVERIFY(ok);
    QVERIFY(errorText.isEmpty());
    QCOMPARE(result.value(QStringLiteral("page")).toInt(), 3);
    QCOMPARE(result.value(QStringLiteral("objects")).toArray().first().toObject().value(QStringLiteral("text")).toString(), QStringLiteral("inspecionado"));
}

void PdfEditControllerTest::inspectPageReturnsStructuredHelperErrors()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString helperPath = writeHelper(dir, QStringLiteral("printf '%s\n' '{\"ok\":false,\"error\":\"pagina fora do intervalo\",\"errorType\":\"ValueError\"}' >&2\nexit 1"));
    QVERIFY(!helperPath.isEmpty());

    const QProcessEnvironment originalEnvironment = QProcessEnvironment::systemEnvironment();
    qputenv("PATH", QFile::encodeName(dir.path()));

    PdfEditController controller;
    QJsonObject result;
    QString errorText;
    const bool ok = controller.inspectPage(QStringLiteral("/tmp/fake.pdf"), 9, &result, &errorText);

    qputenv("PATH", originalEnvironment.value(QStringLiteral("PATH")).toUtf8());

    QVERIFY(!ok);
    QCOMPARE(errorText, QStringLiteral("pagina fora do intervalo"));
    QVERIFY(result.isEmpty());
}

void PdfEditControllerTest::helperInfoReturnsStructuredJson()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString helperPath = writeHelper(dir,
                                           QStringLiteral("test \"$1\" = info || exit 2\n"
                                                          "printf '%s\n' '{\"ok\":true,\"helperVersion\":\"0.7.0-track0\",\"protocol\":{\"currentVersion\":1,\"supportedVersions\":[1]},\"cache\":{\"bytes\":12},\"telemetry\":{\"enabled\":false}}'\n"
                                                          "exit 0"));
    QVERIFY(!helperPath.isEmpty());

    const QProcessEnvironment originalEnvironment = QProcessEnvironment::systemEnvironment();
    qputenv("PATH", QFile::encodeName(dir.path()));

    PdfEditController controller;
    QJsonObject result;
    QString errorText = QStringLiteral("old error");
    const bool ok = controller.helperInfo(&result, &errorText);

    qputenv("PATH", originalEnvironment.value(QStringLiteral("PATH")).toUtf8());

    QVERIFY(ok);
    QVERIFY(errorText.isEmpty());
    QCOMPARE(result.value(QStringLiteral("helperVersion")).toString(), QStringLiteral("0.7.0-track0"));
    QCOMPARE(result.value(QStringLiteral("protocol")).toObject().value(QStringLiteral("currentVersion")).toInt(), 1);
    QCOMPARE(result.value(QStringLiteral("cache")).toObject().value(QStringLiteral("bytes")).toInt(), 12);
}

QTEST_MAIN(PdfEditControllerTest)
#include "pdfeditcontrollertest.moc"
