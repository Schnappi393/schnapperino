// SPDX-FileCopyrightText: 2026 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#pragma once

#include <pajlada/signals/signalholder.hpp>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QTimer>

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace chatterino {

struct Emote;
using EmotePtr = std::shared_ptr<const Emote>;
class Paint;

class CyexTvBadges final : public QObject
{
    Q_OBJECT

public:
    CyexTvBadges() = default;

    void initialize();

    std::optional<EmotePtr> getBadge(const QString &userID);
    std::optional<EmotePtr> getKickBadge(uint64_t kickID);

    void registerUser(const QString &userID, const QString &loginName,
                      bool kick = false);
    std::shared_ptr<Paint> getPaint(const QString &userName, bool kick) const;
    std::shared_ptr<Paint> getPaintById(const QString &paintId) const;

    void setUserBadge(const QString &userID,
                      const std::optional<QString> &badgeId,
                      EmotePtr fallbackEmote = {});
    void setUserPaint(const QString &userID, const QString &loginName,
                      const std::optional<QString> &paintId,
                      std::shared_ptr<Paint> fallbackPaint = {});

    static EmotePtr makeBadgeFromGraphQL(const QJsonObject &badgeObj);
    static std::shared_ptr<Paint> makePaintFromGraphQL(
        const QJsonObject &paintObj);

    void load(const std::function<void(bool)> &onDone = {});
    void reload(const std::function<void(bool)> &onDone = {});

private:
    struct CachedUser {
        QString badgeId;
        QString paintId;
        std::chrono::steady_clock::time_point fetchedAt;
        std::chrono::steady_clock::time_point pinnedUntil{};
        std::chrono::steady_clock::time_point paintPinnedUntil{};
    };

    void ensureUserScheduled(const QString &userID, bool kick);
    bool applyCatalog(const QByteArray &payload);
    void scheduleFlush();
    void flushPending();
    void lookupBatch(const QString &platform, std::vector<QString> ids);
    void trimCacheLocked(std::unordered_map<QString, CachedUser> &cache);
    void finishCatalogCallbacks(bool success);

    QTimer refreshTimer_;
    QTimer flushTimer_;
    pajlada::Signals::SignalHolder signalHolder_;

    mutable std::shared_mutex mutex_;
    std::unordered_map<QString, EmotePtr> catalog_;
    std::unordered_map<QString, std::shared_ptr<Paint>> paintCatalog_;
    std::unordered_map<QString, CachedUser> twitchUsers_;
    std::unordered_map<QString, CachedUser> kickUsers_;
    std::unordered_map<QString, QString> twitchLoginToId_;
    std::unordered_map<QString, QString> kickLoginToId_;
    QString etag_;
    bool initialized_ = false;
    bool catalogInFlight_ = false;
    std::vector<std::function<void(bool)>> pendingCallbacks_;

    std::mutex pendingMutex_;
    std::unordered_set<QString> pendingTwitch_;
    std::unordered_set<QString> pendingKick_;
    std::unordered_set<QString> inFlightTwitch_;
    std::unordered_set<QString> inFlightKick_;
};

}  // namespace chatterino
