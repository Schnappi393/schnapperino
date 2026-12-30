// SPDX-FileCopyrightText: 2026 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#include "providers/betterino/BetterinoBadges.hpp"

#include "common/Literals.hpp"
#include "common/network/NetworkRequest.hpp"
#include "common/network/NetworkResult.hpp"
#include "common/QLogging.hpp"
#include "messages/Emote.hpp"
#include "messages/Image.hpp"
#include "messages/ImageSet.hpp"
#include "singletons/Settings.hpp"
#include "singletons/WindowManager.hpp"

#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QUrl>

#include <algorithm>
#include <chrono>
#include <mutex>

namespace chatterino {

using namespace chatterino::literals;
using namespace std::chrono_literals;

namespace {

constexpr auto BADGES_URL = "https://api.betterino.com/v1/badges/all";
constexpr qsizetype MAX_PAYLOAD_SIZE = 32 * 1024 * 1024;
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
    return host == u"cdn.betterino.com"_s || host == u"cdn.ddrx.at"_s;
}

ImageSet makeBetterinoImageSet(const QString &imageUrl)
{
    const Url url{imageUrl};
    return ImageSet{
        Image::fromAutoscaledUrl(url, BADGE_BASE_SIZE.width()),
        Image::fromUrl(url, 0.5, BADGE_BASE_SIZE * 2),
        Image::fromUrl(url, 0.25, BADGE_BASE_SIZE * 4),
    };
}

// Note: do NOT use "animated_image_url" for selected_badge — in Betterino's
// live JSON that is the Tomoe 0 base animation, whereas "animated_url" is the
// resolved display_tomoe_level animation (including t5-spin when display_t6).
QString pickValidImageUrl(const QJsonObject &obj)
{
    for (const QStringView key : {
             u"animated_url",
             u"url",
             u"image_url",
             u"base_image_url",
         })
    {
        const auto candidate = obj.value(key).toString().trimmed();
        if (!candidate.isEmpty() && validImageUrl(candidate))
        {
            return candidate;
        }
    }
    return {};
}

QString jsonIdToString(const QJsonValue &val)
{
    if (val.isString())
    {
        return val.toString().trimmed();
    }
    if (val.isDouble())
    {
        return QString::number(val.toInteger());
    }
    return {};
}

}  // namespace

void BetterinoBadges::initialize()
{
    this->refreshTimer_.setInterval(REFRESH_INTERVAL);
    QObject::connect(&this->refreshTimer_, &QTimer::timeout, this, [this] {
        if (getSettings()->showBadgesBetterino)
        {
            this->load();
        }
    });
    this->refreshTimer_.start();

    // Nothing is requested from Betterino while its badges are turned off
    getSettings()->showBadgesBetterino.connect(
        [this](bool enabled, const auto &) {
            if (!enabled)
            {
                return;
            }
            if (!this->initialized_)
            {
                QTimer::singleShot(3700, this, [this] {
                    if (getSettings()->showBadgesBetterino)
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

std::optional<BetterinoBadge> BetterinoBadges::getBadge(
    const QString &userID) const
{
    std::shared_lock lock(this->mutex_);
    const auto found = this->users_.find(userID);
    if (found == this->users_.end())
    {
        return std::nullopt;
    }
    return found->second;
}

std::optional<BetterinoBadge> BetterinoBadges::parseSelectedBadge(
    const QJsonObject &obj)
{
    if (obj.isEmpty())
    {
        return std::nullopt;
    }

    const auto selectedType = obj.value(u"selected_type"_s).toString().trimmed();
    if (selectedType == u"none"_s)
    {
        return std::nullopt;
    }

    const auto badgeUrl = pickValidImageUrl(obj);
    if (badgeUrl.isEmpty())
    {
        return std::nullopt;
    }

    QString title;
    for (const QStringView key : {
             u"name",
             u"variant_name",
             u"badge_name",
             u"variant_slug",
         })
    {
        title = obj.value(key).toString().trimmed();
        if (!title.isEmpty())
        {
            break;
        }
    }
    if (title.isEmpty())
    {
        title = u"Betterino"_s;
    }

    EmotePtr frameEmote;
    QString frameName;
    const auto frameValue = obj.value(u"frame"_s);
    if (frameValue.isObject())
    {
        const auto frameObj = frameValue.toObject();
        const auto frameUrl = pickValidImageUrl(frameObj);
        if (!frameUrl.isEmpty())
        {
            auto frameId = jsonIdToString(frameObj.value(u"id"_s));
            if (frameId.isEmpty())
            {
                frameId = jsonIdToString(obj.value(u"frame_id"_s));
            }
            if (frameId.isEmpty())
            {
                frameId = u"unknown"_s;
            }
            frameName = frameObj.value(u"name"_s).toString().trimmed();
            const auto frameTooltip =
                frameName.isEmpty() ? u"Betterino Frame"_s : frameName;
            frameEmote = std::make_shared<const Emote>(Emote{
                .name = EmoteName{u"betterino:frame:"_s + frameId},
                .images = makeBetterinoImageSet(frameUrl),
                .tooltip = Tooltip{frameTooltip.toHtmlEscaped()},
                .homePage = Url{u"https://betterino.com/badges"_s},
                .id = EmoteId{u"frame:"_s + frameId},
            });
        }
    }

    auto tooltipText = title.startsWith(u"betterino"_s, Qt::CaseInsensitive)
                           ? title
                           : u"Betterino "_s + title;
    if (!frameName.isEmpty())
    {
        tooltipText += u" ("_s + frameName + u")"_s;
    }

    auto idPart = obj.value(u"variant_slug"_s).toString().trimmed();
    if (idPart.isEmpty())
    {
        idPart = jsonIdToString(obj.value(u"id"_s));
    }
    if (idPart.isEmpty())
    {
        idPart = jsonIdToString(obj.value(u"user_badge_id"_s));
    }
    if (idPart.isEmpty())
    {
        idPart = u"badge"_s;
    }

    QString badgeId =
        (selectedType.isEmpty() ? u"user_badge"_s : selectedType) + u":"_s +
        idPart;
    if (obj.contains(u"display_tomoe_level"_s) ||
        obj.contains(u"tomoe_level"_s))
    {
        const auto level = obj.contains(u"display_tomoe_level"_s)
                               ? obj.value(u"display_tomoe_level"_s).toInt()
                               : obj.value(u"tomoe_level"_s).toInt();
        badgeId += u":t"_s + QString::number(level);
    }
    if (obj.value(u"display_t6"_s).toBool())
    {
        badgeId += u":spin"_s;
    }

    auto badgeEmote = std::make_shared<const Emote>(Emote{
        .name = EmoteName{u"betterino:"_s + badgeId},
        .images = makeBetterinoImageSet(badgeUrl),
        .tooltip = Tooltip{tooltipText.toHtmlEscaped()},
        .homePage = Url{u"https://betterino.com/badges"_s},
        .id = EmoteId{badgeId},
    });

    return BetterinoBadge{
        .badge = std::move(badgeEmote),
        .frame = std::move(frameEmote),
    };
}

bool BetterinoBadges::applyPayload(const QByteArray &payload)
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
    const auto usersValue = root.value(u"users"_s);
    if (!usersValue.isObject())
    {
        return false;
    }

    const auto usersObj = usersValue.toObject();
    if (usersObj.size() > 200000)
    {
        return false;
    }

    std::unordered_map<QString, BetterinoBadge> users;
    for (auto it = usersObj.constBegin(); it != usersObj.constEnd(); ++it)
    {
        if (!validUserId(it.key()) || !it.value().isObject())
        {
            continue;
        }
        const auto selectedValue =
            it.value().toObject().value(u"selected_badge"_s);
        if (!selectedValue.isObject())
        {
            continue;
        }
        if (auto parsed = parseSelectedBadge(selectedValue.toObject()))
        {
            users.emplace(it.key(), std::move(*parsed));
        }
    }

    const auto count = users.size();
    {
        std::unique_lock lock(this->mutex_);
        this->users_.swap(users);
    }

    qCDebug(chatterinoApp) << "[Betterino] Loaded badges for" << count
                           << "users";
    return true;
}

void BetterinoBadges::reload(const std::function<void(bool)> &onDone)
{
    {
        std::unique_lock lock(this->mutex_);
        this->etag_.clear();
    }
    this->load(onDone);
}

void BetterinoBadges::setUserBadge(const QString &userID,
                                   std::optional<BetterinoBadge> badge)
{
    if (!validUserId(userID))
    {
        return;
    }
    {
        std::unique_lock lock(this->mutex_);
        if (!badge || !badge->badge)
        {
            this->users_.erase(userID);
        }
        else
        {
            this->users_[userID] = std::move(*badge);
        }
    }
    WindowManager::notifyBadgesUpdated(userID);
}

void BetterinoBadges::load(const std::function<void(bool)> &onDone)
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
                    << "[Betterino] Ignoring an invalid badge feed.";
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
                << "[Betterino] Badge request failed:" << result.formatError();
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
