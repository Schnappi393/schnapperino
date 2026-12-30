// SPDX-FileCopyrightText: 2026 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#pragma once

#include <pajlada/signals/signalholder.hpp>
#include <QObject>
#include <QString>
#include <QTimer>

#include <cstdint>
#include <functional>
#include <memory>
#include <shared_mutex>
#include <unordered_map>
#include <vector>

namespace chatterino {

struct Emote;
using EmotePtr = std::shared_ptr<const Emote>;

class UChatBadges : public QObject
{
    Q_OBJECT

public:
    UChatBadges() = default;

    void initialize();

    std::vector<EmotePtr> getBadges(const QString &userID) const;
    std::vector<EmotePtr> getKickBadges(uint64_t kickID) const;

    void load(const std::function<void(bool)> &onDone = {});
    void reload(const std::function<void(bool)> &onDone = {});

private:
    bool applyPayload(const QByteArray &payload);

    QTimer refreshTimer_;
    pajlada::Signals::SignalHolder signalHolder_;
    mutable std::shared_mutex mutex_;
    std::unordered_map<QString, std::vector<EmotePtr>> twitchUsers_;
    std::unordered_map<uint64_t, std::vector<EmotePtr>> kickUsers_;
    QString etag_;
    bool initialized_ = false;
    bool requestInFlight_ = false;
};

}  // namespace chatterino
