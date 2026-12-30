// SPDX-FileCopyrightText: 2026 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#pragma once

#include <pajlada/signals/signalholder.hpp>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QTimer>

#include <functional>
#include <memory>
#include <shared_mutex>
#include <unordered_map>
#include <vector>

namespace chatterino {

struct Emote;
using EmotePtr = std::shared_ptr<const Emote>;

class TurtegBotBadges final : public QObject
{
    Q_OBJECT

public:
    TurtegBotBadges() = default;

    void initialize();

    std::vector<EmotePtr> getBadges(const QString &userID) const;
    void setUserBadge(const QString &userID, EmotePtr badge);

    static EmotePtr makeBadgeFromJson(const QJsonObject &obj);

    void load(const std::function<void(bool)> &onDone = {});
    void reload(const std::function<void(bool)> &onDone = {});

private:
    bool applyPayload(const QByteArray &payload);
    void finishCallbacks(bool success);

    QTimer refreshTimer_;
    pajlada::Signals::SignalHolder signalHolder_;

    mutable std::shared_mutex mutex_;
    std::unordered_map<QString, std::vector<EmotePtr>> users_;
    QString etag_;
    bool initialized_ = false;
    bool requestInFlight_ = false;
    std::vector<std::function<void(bool)>> pendingCallbacks_;
};

}  // namespace chatterino
