// SPDX-FileCopyrightText: 2026 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#include "providers/uchat/UChatBadges.hpp"

#include "common/Literals.hpp"
#include "common/network/NetworkRequest.hpp"
#include "common/network/NetworkResult.hpp"
#include "common/QLogging.hpp"
#include "messages/Emote.hpp"
#include "messages/Image.hpp"
#include "messages/ImageSet.hpp"
#include "singletons/Settings.hpp"
#include "singletons/WindowManager.hpp"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>

#include <algorithm>
#include <chrono>
#include <mutex>

namespace chatterino {

using namespace chatterino::literals;
using namespace std::chrono_literals;

namespace {

constexpr auto BADGES_URL = "https://api.unii.dev/badges";
constexpr auto IMAGE_HOST = "cdn.unii.dev";
constexpr qsizetype MAX_PAYLOAD_SIZE = 4 * 1024 * 1024;
constexpr auto REFRESH_INTERVAL = 5min;
constexpr QSize BADGE_BASE_SIZE(18, 18);

bool validUserId(const QString &id)
{
    return !id.isEmpty() && id.size() <= 20 && id.front() != u'0' &&
           std::ranges::all_of(id, [](QChar c) {
               return c >= u'0' && c <= u'9';
           });
}

bool validImageUrl(const QString &value)
{
    const QUrl url(value, QUrl::StrictMode);
    return !value.isEmpty() && value.size() <= 2048 && url.isValid() &&
           url.scheme() == u"https"_s &&
           url.host() == QLatin1StringView(IMAGE_HOST) &&
           url.userInfo().isEmpty() && url.port(-1) == -1 &&
           !url.hasFragment();
}

EmotePtr makeBadge(const QString &groupName, const QJsonObject &obj)
{
    const auto id = obj.value(u"id"_s).toString().trimmed();
    if (id.isEmpty() || id.size() > 128)
    {
        return nullptr;
    }

    const auto imgs = obj.value(u"imgs"_s).toObject();
    auto chosen = imgs.value(u"animated"_s).toObject();
    auto img1 = chosen.value(u"1x"_s).toString().trimmed();
    if (!validImageUrl(img1))
    {
        chosen = imgs.value(u"static"_s).toObject();
        img1 = chosen.value(u"1x"_s).toString().trimmed();
        if (!validImageUrl(img1))
        {
            return nullptr;
        }
    }

    auto img2 = chosen.value(u"2x"_s).toString().trimmed();
    if (img2.isEmpty())
    {
        img2 = img1;
    }
    else if (!validImageUrl(img2))
    {
        return nullptr;
    }

    auto img4 = chosen.value(u"4x"_s).toString().trimmed();
    if (img4.isEmpty())
    {
        img4 = chosen.value(u"3x"_s).toString().trimmed();
    }
    if (img4.isEmpty())
    {
        img4 = img2;
    }
    else if (!validImageUrl(img4))
    {
        return nullptr;
    }

    auto title = obj.value(u"title"_s).toString().trimmed();
    if (title.isEmpty())
    {
        title = obj.value(u"type"_s).toString().trimmed();
    }
    if (title.isEmpty())
    {
        title = groupName + u" "_s + id;
    }

    const auto fullId = groupName + u":"_s + id;
    return std::make_shared<const Emote>(Emote{
        .name = EmoteName{u"uchat:"_s + fullId},
        .images =
            ImageSet{
                Image::fromUrl(Url{img1}, 1.0, BADGE_BASE_SIZE),
                Image::fromUrl(Url{img2}, 0.5, BADGE_BASE_SIZE * 2),
                Image::fromUrl(Url{img4}, 0.25, BADGE_BASE_SIZE * 4),
            },
        .tooltip = Tooltip{title.toHtmlEscaped()},
        .homePage = Url{u"https://chat.unii.dev/"_s},
        .id = EmoteId{fullId},
    });
}

void appendUnique(std::vector<EmotePtr> &list, const EmotePtr &emote)
{
    if (std::ranges::find(list, emote) == list.end())
    {
        list.push_back(emote);
    }
}

}  // namespace

void UChatBadges::initialize()
{
    this->refreshTimer_.setInterval(REFRESH_INTERVAL);
    QObject::connect(&this->refreshTimer_, &QTimer::timeout, this, [this] {
        if (getSettings()->showBadgesUChat)
        {
            this->load();
        }
    });
    this->refreshTimer_.start();

    // Nothing is requested from api.unii.dev while its badges are turned off
    getSettings()->showBadgesUChat.connect(
        [this](bool enabled, const auto &) {
            if (!enabled)
            {
                return;
            }
            if (!this->initialized_)
            {
                QTimer::singleShot(4100, this, [this] {
                    if (getSettings()->showBadgesUChat)
                    {
                        this->load();
                    }
                });
            }
            else
            {
                this->load();
            }
        },
        this->signalHolder_);
    this->initialized_ = true;
}

std::vector<EmotePtr> UChatBadges::getBadges(const QString &userID) const
{
    std::shared_lock lock(this->mutex_);
    const auto found = this->twitchUsers_.find(userID);
    if (found == this->twitchUsers_.end())
    {
        return {};
    }
    return found->second;
}

std::vector<EmotePtr> UChatBadges::getKickBadges(uint64_t kickID) const
{
    std::shared_lock lock(this->mutex_);
    const auto found = this->kickUsers_.find(kickID);
    if (found == this->kickUsers_.end())
    {
        return {};
    }
    return found->second;
}

bool UChatBadges::applyPayload(const QByteArray &payload)
{
    if (payload.isEmpty() || payload.size() > MAX_PAYLOAD_SIZE)
    {
        return false;
    }

    QJsonParseError parseError;
    const auto document = QJsonDocument::fromJson(payload, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject())
    {
        return false;
    }

    const auto root = document.object();
    std::vector<QString> groupOrder;
    if (root.value(u"UChat"_s).isArray())
    {
        groupOrder.push_back(u"UChat"_s);
    }

    std::vector<QString> otherGroups;
    for (auto it = root.constBegin(); it != root.constEnd(); ++it)
    {
        if (it.key() != u"UChat"_s && it.value().isArray())
        {
            otherGroups.push_back(it.key());
        }
    }
    std::ranges::sort(otherGroups);
    for (auto &group : otherGroups)
    {
        groupOrder.push_back(std::move(group));
    }

    std::unordered_map<QString, std::vector<EmotePtr>> twitchUsers;
    std::unordered_map<uint64_t, std::vector<EmotePtr>> kickUsers;

    for (const auto &groupName : groupOrder)
    {
        const auto badgesArr = root.value(groupName).toArray();
        for (const auto &badgeVal : badgesArr)
        {
            if (!badgeVal.isObject())
            {
                continue;
            }
            const auto badgeObj = badgeVal.toObject();
            const auto emote = makeBadge(groupName, badgeObj);
            if (!emote)
            {
                continue;
            }

            const auto usersVal = badgeObj.value(u"users"_s);
            if (usersVal.isArray())
            {
                for (const auto &uVal : usersVal.toArray())
                {
                    const auto userId = uVal.toString().trimmed();
                    if (validUserId(userId))
                    {
                        appendUnique(twitchUsers[userId], emote);
                    }
                }
            }
            else if (usersVal.isObject())
            {
                const auto usersObj = usersVal.toObject();
                for (const auto &uVal : usersObj.value(u"twitch"_s).toArray())
                {
                    const auto userId = uVal.toString().trimmed();
                    if (validUserId(userId))
                    {
                        appendUnique(twitchUsers[userId], emote);
                    }
                }
                for (const auto &uVal : usersObj.value(u"kick"_s).toArray())
                {
                    const auto rawId = uVal.toString().trimmed();
                    bool ok = false;
                    const uint64_t kickId = rawId.toULongLong(&ok);
                    if (ok && kickId > 0)
                    {
                        appendUnique(kickUsers[kickId], emote);
                    }
                }
            }
        }
    }

    const auto twitchCount = twitchUsers.size();
    const auto kickCount = kickUsers.size();
    {
        std::unique_lock lock(this->mutex_);
        this->twitchUsers_.swap(twitchUsers);
        this->kickUsers_.swap(kickUsers);
    }

    qCDebug(chatterinoApp) << "[UChat] Loaded badges for" << twitchCount
                           << "Twitch and" << kickCount << "Kick users";
    return true;
}

void UChatBadges::reload(const std::function<void(bool)> &onDone)
{
    {
        std::unique_lock lock(this->mutex_);
        this->etag_.clear();
    }
    this->load(onDone);
}

void UChatBadges::load(const std::function<void(bool)> &onDone)
{
    {
        std::unique_lock lock(this->mutex_);
        if (this->requestInFlight_)
        {
            lock.unlock();
            if (onDone)
            {
                onDone(false);
            }
            return;
        }
        this->requestInFlight_ = true;
    }

    auto request = NetworkRequest(QUrl(QString::fromLatin1(BADGES_URL)))
                       .header("Accept", "application/json")
                       .timeout(10000)
                       .caller(this);
    {
        std::shared_lock lock(this->mutex_);
        if (!this->etag_.isEmpty())
        {
            request = std::move(request).header("If-None-Match", this->etag_);
        }
    }

    std::move(request)
        .onSuccess([this, onDone](const NetworkResult &result) {
            if (result.status() == 304)
            {
                if (onDone)
                {
                    onDone(true);
                }
                return;
            }

            if (!this->applyPayload(result.getData()))
            {
                qCWarning(chatterinoApp)
                    << "[UChat] Ignoring an invalid badge feed.";
                if (onDone)
                {
                    onDone(false);
                }
                return;
            }

            {
                std::unique_lock lock(this->mutex_);
                if (!result.etag().isEmpty())
                {
                    this->etag_ = result.etag();
                }
            }

            WindowManager::notifyBadgesUpdated();
            if (onDone)
            {
                onDone(true);
            }
        })
        .onError([onDone](const NetworkResult &result) {
            if (result.status() == 304)
            {
                if (onDone)
                {
                    onDone(true);
                }
                return;
            }

            qCWarning(chatterinoApp)
                << "[UChat] Badge request failed:" << result.formatError();
            if (onDone)
            {
                onDone(false);
            }
        })
        .finally([this] {
            std::unique_lock lock(this->mutex_);
            this->requestInFlight_ = false;
        })
        .execute();
}

}  // namespace chatterino
