// SPDX-FileCopyrightText: 2026 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#pragma once

#include "common/Aliases.hpp"

#include <pajlada/signals/signalholder.hpp>
#include <QObject>
#include <QString>
#include <QTimer>

#include <functional>
#include <memory>
#include <optional>
#include <shared_mutex>
#include <unordered_map>

class QJsonObject;

namespace chatterino {

struct Emote;
using EmotePtr = std::shared_ptr<const Emote>;

struct BetterinoBadge {
    EmotePtr badge;
    EmotePtr frame;  // optional overlay frame, may be nullptr
};

class BetterinoBadges : public QObject
{
    Q_OBJECT

public:
    BetterinoBadges() = default;

    void initialize();

    std::optional<BetterinoBadge> getBadge(const QString &userID) const;

    void load(const std::function<void(bool)> &onDone = {});
    void reload(const std::function<void(bool)> &onDone = {});

    void setUserBadge(const QString &userID,
                      std::optional<BetterinoBadge> badge);

    static std::optional<BetterinoBadge> parseSelectedBadge(
        const QJsonObject &obj);

private:
    bool applyPayload(const QByteArray &payload);

    QTimer refreshTimer_;
    pajlada::Signals::SignalHolder signalHolder_;
    mutable std::shared_mutex mutex_;
    std::unordered_map<QString, BetterinoBadge> users_;
    QString etag_;
    bool initialized_ = false;
    bool requestInFlight_ = false;
};

}  // namespace chatterino
