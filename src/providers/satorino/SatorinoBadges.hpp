// SPDX-FileCopyrightText: 2026 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#pragma once

#include <pajlada/signals/signalholder.hpp>
#include <QByteArray>
#include <QHashFunctions>
#include <QObject>
#include <QString>
#include <QTimer>

#include <functional>
#include <memory>
#include <shared_mutex>
#include <unordered_map>
#include <vector>

class QJsonObject;

namespace chatterino {

struct Emote;
using EmotePtr = std::shared_ptr<const Emote>;

/// Badges from Satorino, read from Satorino's public v2 badge feed.
class SatorinoBadges final : public QObject
{
public:
    /// Starts loading the badges; called once when the app starts
    void initialize();

    /// Returns all Satorino badges a Twitch user is wearing, in display order
    std::vector<EmotePtr> getBadges(const QString &userID) const;

    /// Loads the badges, replacing the ones loaded before.
    ///
    /// @param onDone called once the answer is there, with whether loading
    ///               worked
    void load(const std::function<void(bool)> &onDone = {});

    /// Clears the saved ETag and fetches the badge feed again.
    void reload(const std::function<void(bool)> &onDone = {});

    /// Updates a single user's cached badges immediately (e.g. after changing
    /// them in the badge picker) and notifies windows to redraw.
    void setUserBadges(const QString &userID, std::vector<EmotePtr> badges);

    /// Builds a Satorino badge Emote from a catalogue or cosmetic JSON entry.
    static EmotePtr makeBadgeFromJson(const QString &artworkId,
                                      const QJsonObject &obj);

private:
    bool applyPayload(const QByteArray &payload);

    mutable std::shared_mutex mutex_;
    std::unordered_map<QString, std::vector<EmotePtr>> users_;
    QByteArray etag_;
    bool requestInFlight_ = false;
    bool initialized_ = false;

    QTimer refreshTimer_;
    pajlada::Signals::SignalHolder signalHolder_;
};

}  // namespace chatterino
