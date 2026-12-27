// SPDX-FileCopyrightText: 2026 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#include "providers/satorino/SatorinoBadges.hpp"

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

constexpr auto SATORINO_ORIGIN = "https://satorino.satos.cc";
constexpr auto BADGES_URL = "https://satorino.satos.cc/api/v2/badges";
constexpr auto IMAGE_HOST = "satorino.satos.cc";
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
    return value.size() <= 2048 && url.isValid() && url.scheme() == u"https"_s &&
           url.host() == QLatin1StringView(IMAGE_HOST) &&
           url.userInfo().isEmpty() && url.port(-1) == -1 &&
           !url.hasFragment();
}

QString resolveBadgeUrl(const QString &raw)
{
    if (raw.startsWith(u'/'))
    {
        return QString::fromLatin1(SATORINO_ORIGIN) + raw;
    }
    return raw;
}

EmotePtr makeBadge(const QString &artworkId, const QJsonObject &obj)
{
    if (artworkId.isEmpty() || artworkId.size() > 128)
    {
        return nullptr;
    }

    const auto img1 = resolveBadgeUrl(obj.value(u"image1x"_s).toString());
    if (!validImageUrl(img1))
    {
        return nullptr;
    }

    auto img2 = resolveBadgeUrl(obj.value(u"image2x"_s).toString());
    if (img2.isEmpty())
    {
        img2 = img1;
    }
    else if (!validImageUrl(img2))
    {
        return nullptr;
    }

    auto img3 = resolveBadgeUrl(obj.value(u"image3x"_s).toString());
    if (img3.isEmpty())
    {
        img3 = img2;
    }
    else if (!validImageUrl(img3))
    {
        return nullptr;
    }

    auto title = obj.value(u"name"_s).toString().trimmed();
    if (title.isEmpty())
    {
        title = obj.value(u"pickerName"_s).toString().trimmed();
    }
    if (title.isEmpty())
    {
        title = artworkId;
    }
    if (!artworkId.startsWith(u"custom-"_s) && !title.isEmpty() &&
        title.front() >= u'a' && title.front() <= u'z')
    {
        title[0] = title.front().toUpper();
    }

    const auto tooltip =
        (title.startsWith(u"satorino"_s, Qt::CaseInsensitive)
             ? title
             : u"Satorino "_s + title)
            .toHtmlEscaped();

    return std::make_shared<const Emote>(Emote{
        .name = EmoteName{u"satorino:"_s + artworkId},
        .images =
            ImageSet{
                Image::fromUrl(Url{img1}, 1.0, BADGE_BASE_SIZE),
                Image::fromUrl(Url{img2}, 0.5, BADGE_BASE_SIZE * 2),
                Image::fromUrl(Url{img3}, 0.25, BADGE_BASE_SIZE * 4),
            },
        .tooltip = Tooltip{tooltip},
        .homePage = Url{u"https://satorino.satos.cc"_s},
        .id = EmoteId{artworkId},
    });
}

}  // namespace

void SatorinoBadges::initialize()
{
    this->refreshTimer_.setInterval(REFRESH_INTERVAL);
    QObject::connect(&this->refreshTimer_, &QTimer::timeout, this, [this] {
        if (getSettings()->showBadgesSatorino)
        {
            this->load();
        }
    });
    this->refreshTimer_.start();

    // Nothing is requested from Satorino while its badges are turned off
    getSettings()->showBadgesSatorino.connect(
        [this](bool enabled, const auto &) {
            if (!enabled)
            {
                return;
            }
            if (!this->initialized_)
            {
                QTimer::singleShot(3500, this, [this] {
                    if (getSettings()->showBadgesSatorino)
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

std::vector<EmotePtr> SatorinoBadges::getBadges(const QString &userID) const
{
    std::shared_lock lock(this->mutex_);
    const auto found = this->users_.find(userID);
    if (found == this->users_.end())
    {
        return {};
    }
    return found->second;
}

bool SatorinoBadges::applyPayload(const QByteArray &payload)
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
    const auto badgesValue = root.value(u"badges"_s);
    const auto usersValue = root.value(u"users"_s);
    if (!badgesValue.isObject() || !usersValue.isObject())
    {
        return false;
    }

    std::unordered_map<QString, EmotePtr> catalog;
    const auto badgesObj = badgesValue.toObject();
    for (auto it = badgesObj.constBegin(); it != badgesObj.constEnd(); ++it)
    {
        if (!it.value().isObject())
        {
            continue;
        }
        if (auto badge = makeBadge(it.key(), it.value().toObject()))
        {
            catalog.emplace(it.key(), std::move(badge));
        }
    }

    const auto usersObj = usersValue.toObject();
    if (usersObj.size() > 200000)
    {
        return false;
    }

    std::unordered_map<QString, std::vector<EmotePtr>> users;
    for (auto it = usersObj.constBegin(); it != usersObj.constEnd(); ++it)
    {
        if (!validUserId(it.key()) || !it.value().isArray())
        {
            continue;
        }

        const auto equipped = it.value().toArray();
        std::vector<EmotePtr> list;
        list.reserve(static_cast<std::size_t>(equipped.size()));
        for (const auto &entry : equipped)
        {
            const auto artworkId = entry.toString();
            const auto badgeIt = catalog.find(artworkId);
            if (badgeIt == catalog.end())
            {
                continue;
            }
            if (std::ranges::find(list, badgeIt->second) == list.end())
            {
                list.push_back(badgeIt->second);
            }
        }

        if (!list.empty())
        {
            users.emplace(it.key(), std::move(list));
        }
    }

    const auto count = users.size();
    {
        std::unique_lock lock(this->mutex_);
        this->users_.swap(users);
    }

    qCDebug(chatterinoApp) << "[Satorino] Loaded badges for" << count
                           << "users";
    return true;
}

void SatorinoBadges::reload(const std::function<void(bool)> &onDone)
{
    {
        std::unique_lock lock(this->mutex_);
        this->etag_.clear();
    }
    this->load(onDone);
}

void SatorinoBadges::setUserBadges(const QString &userID,
                                   std::vector<EmotePtr> badges)
{
    if (!validUserId(userID))
    {
        return;
    }
    {
        std::unique_lock lock(this->mutex_);
        if (badges.empty())
        {
            this->users_.erase(userID);
        }
        else
        {
            this->users_[userID] = std::move(badges);
        }
    }
    WindowManager::notifyBadgesUpdated(userID);
}

EmotePtr SatorinoBadges::makeBadgeFromJson(const QString &artworkId,
                                           const QJsonObject &obj)
{
    return makeBadge(artworkId, obj);
}

void SatorinoBadges::load(const std::function<void(bool)> &onDone)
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
                    << "[Satorino] Ignoring an invalid badge feed.";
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
                << "[Satorino] Badge request failed:" << result.formatError();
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
