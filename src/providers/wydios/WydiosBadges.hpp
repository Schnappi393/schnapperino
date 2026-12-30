// SPDX-FileCopyrightText: 2026 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#pragma once

#include "common/Aliases.hpp"
#include "util/QStringHash.hpp"

#include <pajlada/signals/signal.hpp>
#include <pajlada/signals/signalholder.hpp>
#include <QHash>
#include <QObject>
#include <QString>
#include <QTimer>

#include <chrono>
#include <memory>
#include <shared_mutex>
#include <unordered_map>
#include <vector>

class QJsonObject;

namespace chatterino {

struct Emote;

class WydiosBadges final : public QObject
{
public:
    void initialize();

    // Re-fetches the badges right now.
    void reload();

    // Returns all cached badges belonging to a Twitch user.
    std::vector<std::shared_ptr<const Emote>> getBadges(const UserId &userID);

    void setUserBadge(const QString &userID,
                      std::shared_ptr<const Emote> badge);

    static std::shared_ptr<const Emote> makeBadgeFromJson(
        const QJsonObject &object);

    pajlada::Signals::NoArgSignal badgesUpdated;

private:
    struct LocalOverride {
        std::vector<std::shared_ptr<const Emote>> badges;
        std::chrono::steady_clock::time_point expiresAt;
    };

    bool applyPayload(const QByteArray &payload);
    void requestBadges();

    mutable std::shared_mutex mutex_;

    // Twitch user ID -> badges.
    QHash<QString, std::vector<std::shared_ptr<const Emote>>> users_;
    std::unordered_map<QString, LocalOverride> localOverrides_;

    bool requestInFlight_ = false;

    QTimer refreshTimer_;
    pajlada::Signals::SignalHolder signalHolder_;
};

}  // namespace chatterino
