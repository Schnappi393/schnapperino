// SPDX-FileCopyrightText: 2026 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#include "providers/turtegbot/TurtegBotBadges.hpp"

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

constexpr auto BADGES_URL = "https://turteg-api.xslash.ovh/v1/ffz/badges";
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
    if (value.isEmpty() || value.size() > 2048 || !url.isValid() ||
        url.scheme() != u"https"_s || !url.userInfo().isEmpty() ||
        url.port(-1) != -1 || url.hasFragment())
    {
        return false;
    }

    const auto host = url.host();
    return host == u"i.xslash.ovh"_s || host == u"turteg.xslash.ovh"_s ||
           host == u"turteg-api.xslash.ovh"_s;
}

}  // namespace

EmotePtr TurtegBotBadges::makeBadgeFromJson(const QJsonObject &obj)
{
    const auto id = obj.value(u"id"_s).toString().trimmed();
    if (id.isEmpty() || id.size() > 128)
    {
        return nullptr;
    }

    const auto urls = obj.value(u"urls"_s).toObject();
    auto fallback = obj.value(u"image"_s).toString().trimmed();
    if (!validImageUrl(fallback))
    {
        fallback.clear();
    }

    auto img1 = urls.value(u"1"_s).toString().trimmed();
    if (!validImageUrl(img1))
    {
        img1 = fallback;
    }
    if (!validImageUrl(img1))
    {
        return nullptr;
    }

    auto img2 = urls.value(u"2"_s).toString().trimmed();
    if (!validImageUrl(img2))
    {
        img2 = img1;
    }

    auto img4 = urls.value(u"4"_s).toString().trimmed();
    if (!validImageUrl(img4))
    {
        img4 = urls.value(u"3"_s).toString().trimmed();
    }
    if (!validImageUrl(img4))
    {
        img4 = fallback.isEmpty() ? img2 : fallback;
    }

    auto title = obj.value(u"title"_s).toString().trimmed();
    if (title.isEmpty())
    {
        title = u"TurtegBot Badge"_s;
    }
    else if (!title.contains(u"turtegbot"_s, Qt::CaseInsensitive))
    {
        title = u"TurtegBot "_s + title;
    }

    return std::make_shared<const Emote>(Emote{
        .name = EmoteName{u"turtegbot:"_s + id},
        .images =
            ImageSet{
                Image::fromUrl(Url{img1}, 1.0, BADGE_BASE_SIZE),
                Image::fromUrl(Url{img2}, 0.5, BADGE_BASE_SIZE * 2),
                Image::fromUrl(Url{img4}, 0.25, BADGE_BASE_SIZE * 4),
            },
        .tooltip = Tooltip{title.toHtmlEscaped()},
        .homePage = Url{u"https://turteg.xslash.ovh"_s},
        .id = EmoteId{id},
    });
}

void TurtegBotBadges::initialize()
{
    this->refreshTimer_.setInterval(REFRESH_INTERVAL);
    QObject::connect(&this->refreshTimer_, &QTimer::timeout, this, [this] {
        if (getSettings()->showBadgesTurtegBot)
        {
            this->load();
        }
    });
    this->refreshTimer_.start();

    getSettings()->showBadgesTurtegBot.connect(
        [this](bool enabled, const auto &) {
            if (!enabled)
            {
                return;
            }
            if (!this->initialized_)
            {
                QTimer::singleShot(4500, this, [this] {
                    if (getSettings()->showBadgesTurtegBot)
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

std::vector<EmotePtr> TurtegBotBadges::getBadges(const QString &userID) const
{
    if (!validUserId(userID))
    {
        return {};
    }
    std::shared_lock lock(this->mutex_);
    if (const auto it = this->users_.find(userID); it != this->users_.end())
    {
        return it->second;
    }
    return {};
}

void TurtegBotBadges::setUserBadge(const QString &userID, EmotePtr badge)
{
    if (!validUserId(userID))
    {
        return;
    }
    {
        std::unique_lock lock(this->mutex_);
        if (!badge)
        {
            this->users_.erase(userID);
        }
        else
        {
            this->users_[userID] = {std::move(badge)};
        }
    }
    WindowManager::notifyBadgesUpdated(userID);
}

bool TurtegBotBadges::applyPayload(const QByteArray &payload)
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

    const auto badgesVal = document.object().value(u"badges"_s);
    if (!badgesVal.isArray())
    {
        return false;
    }

    std::unordered_map<QString, std::vector<EmotePtr>> nextUsers;
    for (const auto &val : badgesVal.toArray())
    {
        if (!val.isObject())
        {
            continue;
        }
        const auto obj = val.toObject();
        const auto emote = makeBadgeFromJson(obj);
        if (!emote)
        {
            continue;
        }

        for (const auto &uidVal : obj.value(u"users"_s).toArray())
        {
            const auto uid = uidVal.toString().trimmed();
            if (!validUserId(uid))
            {
                continue;
            }
            auto &list = nextUsers[uid];
            const bool exists =
                std::ranges::any_of(list, [&](const EmotePtr &e) {
                    return e->id == emote->id;
                });
            if (!exists)
            {
                list.push_back(emote);
            }
        }
    }

    const auto count = nextUsers.size();
    {
        std::unique_lock lock(this->mutex_);
        this->users_.swap(nextUsers);
    }

    qCDebug(chatterinoApp) << "[TurtegBot] Loaded badges for" << count
                           << "users";
    return true;
}

void TurtegBotBadges::finishCallbacks(bool success)
{
    std::vector<std::function<void(bool)>> callbacks;
    {
        std::unique_lock lock(this->mutex_);
        this->requestInFlight_ = false;
        callbacks.swap(this->pendingCallbacks_);
    }
    for (auto &cb : callbacks)
    {
        if (cb)
        {
            cb(success);
        }
    }
}

void TurtegBotBadges::reload(const std::function<void(bool)> &onDone)
{
    {
        std::unique_lock lock(this->mutex_);
        this->etag_.clear();
    }
    this->load(onDone);
}

void TurtegBotBadges::load(const std::function<void(bool)> &onDone)
{
    {
        std::unique_lock lock(this->mutex_);
        if (onDone)
        {
            this->pendingCallbacks_.push_back(onDone);
        }
        if (this->requestInFlight_)
        {
            return;
        }
        this->requestInFlight_ = true;
    }

    auto request = NetworkRequest(QUrl(QString::fromLatin1(BADGES_URL)))
                       .header("Accept", "application/json")
                       .timeout(15000)
                       .caller(this);
    {
        std::shared_lock lock(this->mutex_);
        if (!this->etag_.isEmpty())
        {
            request = std::move(request).header("If-None-Match", this->etag_);
        }
    }

    std::move(request)
        .onSuccess([this](const NetworkResult &result) {
            if (result.status() == 304)
            {
                this->finishCallbacks(true);
                return;
            }

            if (!this->applyPayload(result.getData()))
            {
                qCWarning(chatterinoApp)
                    << "[TurtegBot] Ignoring invalid badge feed.";
                this->finishCallbacks(false);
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
            this->finishCallbacks(true);
        })
        .onError([this](const NetworkResult &result) {
            if (result.status() == 304)
            {
                this->finishCallbacks(true);
                return;
            }
            qCWarning(chatterinoApp)
                << "[TurtegBot] Badge request failed:" << result.formatError();
            this->finishCallbacks(false);
        })
        .execute();
}

}  // namespace chatterino
