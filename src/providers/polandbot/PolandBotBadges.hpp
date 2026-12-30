// SPDX-FileCopyrightText: 2026 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#pragma once

#include <pajlada/signals/signalholder.hpp>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>

#include <functional>
#include <memory>
#include <shared_mutex>
#include <unordered_map>
#include <vector>

namespace chatterino {

struct Emote;
using EmotePtr = std::shared_ptr<const Emote>;

struct PolandBotRoleInfo {
    QString slug;
    QString displayName;
    QString description;
    QString image1x;
    QString image2x;
    QString image4x;
    EmotePtr emote;
};

class PolandBotBadges : public QObject
{
    Q_OBJECT

public:
    PolandBotBadges() = default;

    void initialize();

    std::vector<EmotePtr> getBadges(const QString &userID) const;
    std::vector<PolandBotRoleInfo> getAllRoles() const;
    QStringList getUserRoleSlugs(const QString &userID) const;

    void load(const std::function<void(bool)> &onDone = {});
    void reload(const std::function<void(bool)> &onDone = {});

private:
    bool applyPayload(const QByteArray &payload);

    QTimer refreshTimer_;
    pajlada::Signals::SignalHolder signalHolder_;
    mutable std::shared_mutex mutex_;
    std::vector<PolandBotRoleInfo> roles_;
    std::unordered_map<QString, std::vector<EmotePtr>> users_;
    std::unordered_map<QString, QStringList> userRoleSlugs_;
    QString etag_;
    bool initialized_ = false;
    bool requestInFlight_ = false;
};

}  // namespace chatterino
