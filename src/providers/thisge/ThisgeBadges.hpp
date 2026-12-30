// SPDX-FileCopyrightText: 2026 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#pragma once

#include <pajlada/signals/signalholder.hpp>
#include <QObject>
#include <QString>
#include <QTimer>

#include <functional>
#include <memory>
#include <optional>
#include <shared_mutex>
#include <unordered_map>
#include <vector>

namespace chatterino {

struct Emote;
using EmotePtr = std::shared_ptr<const Emote>;

class ThisgeBadges final : public QObject
{
    Q_OBJECT

public:
    ThisgeBadges() = default;

    void initialize();

    std::optional<EmotePtr> getBadge(const QString &loginName) const;
    QString knownBadgeName(const QString &badgeId) const;
    void setUserBadge(const QString &loginName, EmotePtr badge);

    static EmotePtr makeBadge(const QString &id, const QString &name,
                              const QString &imageUrl);

    void load(const std::function<void(bool)> &onDone = {});
    void reload(const std::function<void(bool)> &onDone = {});

private:
    bool applyPayload(const QByteArray &payload);
    void finishCallbacks(bool success);

    QTimer refreshTimer_;
    pajlada::Signals::SignalHolder signalHolder_;

    mutable std::shared_mutex mutex_;
    std::unordered_map<QString, EmotePtr> users_;
    std::unordered_map<QString, QString> knownNames_;
    QString etag_;
    bool initialized_ = false;
    bool requestInFlight_ = false;
    std::vector<std::function<void(bool)>> pendingCallbacks_;
};

}  // namespace chatterino
