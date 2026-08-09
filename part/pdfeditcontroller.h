/*
    SPDX-FileCopyrightText: 2026 Ricardo Kraft

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef OKULAR_PDFEDITCONTROLLER_H
#define OKULAR_PDFEDITCONTROLLER_H

#include <QJsonObject>
#include <QString>

class PdfEditController
{
public:
    QString helperPath() const;
    bool applyOperations(const QString &pdfPath, const QJsonObject &operations, QString *errorText) const;
    bool apply(const QString &pdfPath, const QJsonObject &operations, QString *errorText) const;
    bool inspectPage(const QString &pdfPath, int pageNumber, QJsonObject *result, QString *errorText) const;
    bool helperInfo(QJsonObject *result, QString *errorText) const;
};

#endif
