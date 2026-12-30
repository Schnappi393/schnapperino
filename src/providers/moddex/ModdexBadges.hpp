// SPDX-FileCopyrightText: 2026 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#pragma once

#include "common/websockets/WebSocketPool.hpp"

#include <pajlada/signals/signalholder.hpp>
#include <QByteArray>
#include <QHashFunctions>
#include <QObject>
#include <QString>
#include <QTimer>

#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <shared_mutex>
#include <unordered_map>

namespace chatterino {

struct Emote;
using EmotePtr = std::shared_ptr<const Emote>;

/// Badges from Moddex (api.moddex.tv): each user wears at most one badge,
/// fetched from the public roster and kept current over Moddex's websocket.
class ModdexBadges final : public QObject
{
public:
    /// Starts loading the badges; called once when the app starts
    void initialize();
    ~ModdexBadges() override;

    std::optional<EmotePtr> getBadge(const QString &userID) const;

    void setUserBadge(const QString &userID, const QString &slug,
                      EmotePtr emote = {});

    static EmotePtr makeBadgeFromSlug(const QString &slug, const QString &name,
                                      bool animated);

    /// Loads the badge roster, replacing the ones loaded before.
    ///
    /// @param onDone called once the answer is there, with whether loading
    ///               worked
    void load(const std::function<void(bool)> &onDone = {});

    /// Moddex's websocket pushes live badge changes. These are called on the
    /// GUI thread by the socket's listener.
    void socketOpened(quint64 generation);
    void socketMessage(quint64 generation, const QByteArray &data);
    void socketClosed(quint64 generation);

private:
    bool applyPayload(const QByteArray &payload);
    void connectSocket();
    void disconnectSocket();

    struct LocalOverride {
        QString slug;
        EmotePtr emote;
        std::chrono::steady_clock::time_point expiresAt;
    };

    mutable std::shared_mutex mutex_;
    std::unordered_map<QString, EmotePtr> catalog_;
    std::unordered_map<QString, EmotePtr> users_;
    std::unordered_map<QString, LocalOverride> localOverrides_;
    QByteArray etag_;
    bool requestInFlight_ = false;
    bool initialized_ = false;

    QTimer refreshTimer_;
    std::unique_ptr<WebSocketPool> sockets_;
    WebSocketHandle socket_;
    quint64 socketGeneration_ = 0;
    int reconnectDelay_ = 0;
    QTimer reconnectTimer_;
    QTimer changeTimer_;
    pajlada::Signals::SignalHolder signalHolder_;
};

}  // namespace chatterino
