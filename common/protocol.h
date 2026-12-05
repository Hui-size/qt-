#pragma once

#include <QJsonDocument>
#include <QJsonObject>

namespace Protocol {

constexpr int DefaultPort = 45454;
constexpr int FrameLimit = 16 * 1024;
constexpr int NameLimit = 20;
constexpr int MessageLimit = 1000;

inline QByteArray encode(const QJsonObject &object)
{
    return QJsonDocument(object).toJson(QJsonDocument::Compact) + '\n';
}

inline QJsonObject decode(const QByteArray &frame)
{
    return QJsonDocument::fromJson(frame).object();
}

}
