#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QString>

namespace JsonUtil {

bool readObject(const QString &path, QJsonObject *out, QString *error = nullptr);
bool writeObject(const QString &path, const QJsonObject &object, QString *error = nullptr,
                 bool ownerOnly = false);

} // namespace JsonUtil
