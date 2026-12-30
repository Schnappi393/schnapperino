// SPDX-FileCopyrightText: 2026 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#include "providers/chatty/ChattyBadges.hpp"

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

constexpr auto BADGES_URL = "https://tduva.com/res/badges";
constexpr qsizetype MAX_PAYLOAD_SIZE = 16 * 1024 * 1024;
constexpr auto REFRESH_INTERVAL = 30min;
constexpr QSize BADGE_BASE_SIZE(18, 18);

QString normalizeUrl(const QString &raw)
{
    auto trimmed = raw.trimmed();
    if (trimmed.startsWith(u"//"_s))
    {
        trimmed = u"https:"_s + trimmed;
    }
    return trimmed;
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
    return host == u"tduva.com"_s || host == u"chatty.github.io"_s;
}

bool validHomePage(const QString &value)
{
    const QUrl url(value, QUrl::StrictMode);
    return !value.isEmpty() && value.size() <= 2048 && url.isValid() &&
           url.scheme() == u"https"_s && url.userInfo().isEmpty();
}

EmotePtr makeChattyBadge(const QJsonObject &obj)
{
    const auto version = obj.value(u"version"_s).toString().trimmed();
    if (version.isEmpty() || version.size() > 128)
    {
        return nullptr;
    }

    const auto img1 = normalizeUrl(obj.value(u"image_url"_s).toString());
    if (!validImageUrl(img1))
    {
        return nullptr;
    }
    auto img2 = normalizeUrl(obj.value(u"image_url_2"_s).toString());
    if (!validImageUrl(img2))
    {
        img2 = img1;
    }
    auto img4 = normalizeUrl(obj.value(u"image_url_4"_s).toString());
    if (!validImageUrl(img4))
    {
        img4 = img2;
    }

    auto title = obj.value(u"meta_title"_s).toString().trimmed();
    if (title.isEmpty())
    {
        title = u"Chatty Badge"_s;
    }

    auto home = obj.value(u"meta_url"_s).toString().trimmed();
    if (!validHomePage(home))
    {
        home = u"https://chatty.github.io"_s;
    }

    const auto id = u"chatty:"_s + version;
    return std::make_shared<const Emote>(Emote{
        .name = EmoteName{id},
        .images =
            ImageSet{
                Image::fromUrl(Url{img1}, 1.0, BADGE_BASE_SIZE),
                Image::fromUrl(Url{img2}, 0.5, BADGE_BASE_SIZE * 2),
                Image::fromUrl(Url{img4}, 0.25, BADGE_BASE_SIZE * 4),
            },
        .tooltip = Tooltip{title.toHtmlEscaped()},
        .homePage = Url{home},
        .id = EmoteId{id},
    });
}

void appendUnique(std::vector<EmotePtr> &target, const EmotePtr &emote)
{
    const auto exists = std::ranges::any_of(target, [&](const EmotePtr &e) {
        return e->id == emote->id;
    });
    if (!exists)
    {
        target.push_back(emote);
    }
}

}  // namespace

void ChattyBadges::initialize()
{
    this->refreshTimer_.setInterval(REFRESH_INTERVAL);
    QObject::connect(&this->refreshTimer_, &QTimer::timeout, this, [this] {
        if (getSettings()->showBadgesChatty)
        {
            this->load();
        }
    });
    this->refreshTimer_.start();

    getSettings()->showBadgesChatty.connect(
        [this](bool enabled, const auto &) {
            if (!enabled)
            {
                return;
            }
            if (!this->initialized_)
            {
                QTimer::singleShot(4300, this, [this] {
                    if (getSettings()->showBadgesChatty)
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

std::vector<EmotePtr> ChattyBadges::getBadges(const QString &userID,
                                              const QString &loginName) const
{
    std::vector<EmotePtr> result;
    std::shared_lock lock(this->mutex_);

    if (!userID.isEmpty())
    {
        if (const auto it = this->userIds_.find(userID);
            it != this->userIds_.end())
        {
            for (const auto &emote : it->second)
            {
                appendUnique(result, emote);
            }
        }
    }

    if (!loginName.isEmpty())
    {
        const auto lower = loginName.toLower();
        if (const auto it = this->usernames_.find(lower);
            it != this->usernames_.end())
        {
            for (const auto &emote : it->second)
            {
                appendUnique(result, emote);
            }
        }
    }

    return result;
}

bool ChattyBadges::applyPayload(const QByteArray &payload)
{
    if (payload.isEmpty() || payload.size() > MAX_PAYLOAD_SIZE)
    {
        return false;
    }

    QJsonParseError parseError;
    const auto document = QJsonDocument::fromJson(payload, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isArray())
    {
        return false;
    }

    std::unordered_map<QString, std::vector<EmotePtr>> nextUserIds;
    std::unordered_map<QString, std::vector<EmotePtr>> nextUsernames;

    for (const auto &val : document.array())
    {
        if (!val.isObject())
        {
            continue;
        }
        const auto obj = val.toObject();
        // Strictly ignore ffz and ffzap entries so we never duplicate them.
        if (obj.value(u"id"_s).toString() != u"chatty"_s)
        {
            continue;
        }

        const auto emote = makeChattyBadge(obj);
        if (!emote)
        {
            continue;
        }

        for (const auto &uidVal : obj.value(u"userids"_s).toArray())
        {
            const auto uid = uidVal.toString().trimmed();
            if (!uid.isEmpty())
            {
                appendUnique(nextUserIds[uid], emote);
            }
        }
        for (const auto &nameVal : obj.value(u"usernames"_s).toArray())
        {
            const auto lower = nameVal.toString().trimmed().toLower();
            if (!lower.isEmpty())
            {
                appendUnique(nextUsernames[lower], emote);
            }
        }
    }

    const auto idCount = nextUserIds.size();
    const auto nameCount = nextUsernames.size();
    {
        std::unique_lock lock(this->mutex_);
        this->userIds_.swap(nextUserIds);
        this->usernames_.swap(nextUsernames);
    }

    qCDebug(chatterinoApp) << "[Chatty] Loaded badges for" << idCount
                           << "user IDs and" << nameCount << "usernames";
    return true;
}

void ChattyBadges::finishCallbacks(bool success)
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

void ChattyBadges::reload(const std::function<void(bool)> &onDone)
{
    {
        std::unique_lock lock(this->mutex_);
        this->etag_.clear();
    }
    this->load(onDone);
}

void ChattyBadges::load(const std::function<void(bool)> &onDone)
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
                    << "[Chatty] Ignoring invalid badge feed.";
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
                << "[Chatty] Badge request failed:" << result.formatError();
            this->finishCallbacks(false);
        })
        .execute();
}

}  // namespace chatterino
