// SPDX-FileCopyrightText: 2026 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#pragma once

#include <pajlada/signals/signalholder.hpp>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QTimer>

#include <chrono>
#include <functional>
#include <memory>
#include <shared_mutex>
#include <unordered_map>
#include <vector>

namespace chatterino {

struct Emote;
using EmotePtr = std::shared_ptr<const Emote>;

class CyexDeckBadges final : public QObject
{
    Q_OBJECT

public:
    CyexDeckBadges() = default;

    void initialize();

    std::vector<EmotePtr> getBadges(const QString &userID) const;
    void setUserBadges(const QString &userID, std::vector<EmotePtr> badges);

    static EmotePtr makeBadgeFromGraphQL(const QJsonObject &deckBadgeObj);
    static EmotePtr makePlusBadgeFromGraphQL(const QJsonArray &liveImages);

    void load(const std::function<void(bool)> &onDone = {});
    void reload(const std::function<void(bool)> &onDone = {});

private:
    struct CatalogEntry {
        QString title;
        QString img1;
        QString img2;
        QString img4;
    };
    struct LocalOverride {
        std::vector<EmotePtr> badges;
        std::chrono::steady_clock::time_point expiresAt;
    };

    bool applyCatalog(const QByteArray &payload);
    bool applyUsers(const QByteArray &payload);
    void fetchUsers();
    void finishCallbacks(bool success);

    QTimer refreshTimer_;
    pajlada::Signals::SignalHolder signalHolder_;

    mutable std::shared_mutex mutex_;
    std::unordered_map<QString, CatalogEntry> catalog_;
    std::unordered_map<QString, std::vector<EmotePtr>> users_;
    std::unordered_map<QString, LocalOverride> localOverrides_;
    QString usersEtag_;
    bool initialized_ = false;
    bool requestInFlight_ = false;
    std::vector<std::function<void(bool)>> pendingCallbacks_;
};

}  // namespace chatterino
