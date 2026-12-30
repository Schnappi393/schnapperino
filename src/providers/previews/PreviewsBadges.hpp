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

class PreviewsBadges final : public QObject
{
    Q_OBJECT

public:
    PreviewsBadges() = default;

    void initialize();

    std::optional<EmotePtr> getBadge(const QString &loginName) const;
    std::optional<EmotePtr> getKickBadge(const QString &loginName) const;

    void load(const std::function<void(bool)> &onDone = {});
    void reload(const std::function<void(bool)> &onDone = {});

private:
    bool applyPayload(const QByteArray &payload);
    void finishCallbacks(bool success);
    std::optional<EmotePtr> lookup(
        const std::unordered_map<QString, int> &map,
        const QString &loginName) const;

    QTimer refreshTimer_;
    pajlada::Signals::SignalHolder signalHolder_;
    QString clientUuid_;

    mutable std::shared_mutex mutex_;
    std::unordered_map<QString, int> twitchUsers_;
    std::unordered_map<QString, int> kickUsers_;
    mutable std::unordered_map<int, EmotePtr> emoteCache_;
    bool initialized_ = false;
    bool requestInFlight_ = false;
    std::vector<std::function<void(bool)>> pendingCallbacks_;
};

}  // namespace chatterino
