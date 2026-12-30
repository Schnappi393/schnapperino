// SPDX-FileCopyrightText: 2026 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#include "providers/cyex/CyexDeckBadges.hpp"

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
#include <cmath>
#include <mutex>

namespace chatterino {

using namespace chatterino::literals;
using namespace std::chrono_literals;

namespace {

constexpr auto CATALOG_URL = "https://api.cyex.tv/v1/deck/badges";
constexpr auto USERS_URL =
    "https://api.cyex.tv/v1/deck/badges/users?platform=twitch";
constexpr qsizetype MAX_PAYLOAD_SIZE = 16 * 1024 * 1024;
constexpr auto REFRESH_INTERVAL = 60s;
constexpr auto LOCAL_OVERRIDE_TTL = 10min;
constexpr QSize BADGE_BASE_SIZE(18, 18);

bool sameBadgeIds(const std::vector<EmotePtr> &a,
                  const std::vector<EmotePtr> &b)
{
    if (a.size() != b.size())
    {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        if (!a[i] || !b[i] || a[i]->id.string != b[i]->id.string)
        {
            return false;
        }
    }
    return true;
}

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
    return host == u"api.cyex.app"_s || host == u"cdn.cyex.tv"_s ||
           host == u"api.cyex.tv"_s;
}

struct SizedUrl {
    int size = 0;
    QString url;
};

QString pickClosestSize(const std::vector<SizedUrl> &items, int target)
{
    if (items.empty())
    {
        return {};
    }
    const SizedUrl *best = &items.front();
    int bestDiff = std::abs(best->size - target);
    for (const auto &it : items)
    {
        const int diff = std::abs(it.size - target);
        if (diff < bestDiff || (diff == bestDiff && it.size > best->size))
        {
            best = &it;
            bestDiff = diff;
        }
    }
    return best->url;
}

struct ResolvedImages {
    QString img1;
    QString img2;
    QString img4;

    bool valid() const
    {
        return !this->img1.isEmpty();
    }
};

ResolvedImages parseDeckImageObject(const QJsonObject &imageObj)
{
    const auto filesArr = imageObj.value(u"files"_s).toArray();
    std::vector<SizedUrl> webpAnim;
    std::vector<SizedUrl> fallback;

    for (const auto &val : filesArr)
    {
        if (!val.isObject())
        {
            continue;
        }
        const auto f = val.toObject();
        const auto url = f.value(u"url"_s).toString().trimmed();
        if (!validImageUrl(url))
        {
            continue;
        }
        int size = f.value(u"width"_s).toInt();
        if (size <= 0)
        {
            size = f.value(u"height"_s).toInt(18);
        }
        const auto format = f.value(u"format"_s).toString().toLower();
        const bool isStatic = f.value(u"is_static"_s).toBool();
        if (format == u"webp"_s && !isStatic)
        {
            webpAnim.push_back({.size = size, .url = url});
        }
        else
        {
            fallback.push_back({.size = size, .url = url});
        }
    }

    const auto &chosen = webpAnim.empty() ? fallback : webpAnim;
    if (chosen.empty())
    {
        return {};
    }

    const auto img1 = pickClosestSize(chosen, 18);
    auto img2 = pickClosestSize(chosen, 36);
    auto img4 = pickClosestSize(chosen, 72);
    if (img2.isEmpty())
    {
        img2 = img1;
    }
    if (img4.isEmpty())
    {
        img4 = img2;
    }
    return {.img1 = img1, .img2 = img2, .img4 = img4};
}

ResolvedImages parseGraphQLSizeArray(const QJsonArray &arr)
{
    std::vector<SizedUrl> items;
    for (const auto &val : arr)
    {
        if (!val.isObject())
        {
            continue;
        }
        const auto obj = val.toObject();
        const auto url = obj.value(u"url"_s).toString().trimmed();
        if (!validImageUrl(url))
        {
            continue;
        }
        const int size = obj.value(u"size"_s).toInt(18);
        items.push_back({.size = size, .url = url});
    }
    if (items.empty())
    {
        return {};
    }
    const auto img1 = pickClosestSize(items, 18);
    auto img2 = pickClosestSize(items, 36);
    auto img4 = pickClosestSize(items, 72);
    if (img2.isEmpty())
    {
        img2 = img1;
    }
    if (img4.isEmpty())
    {
        img4 = img2;
    }
    return {.img1 = img1, .img2 = img2, .img4 = img4};
}

QString formatTooltip(const QString &rawTitle, const QString &badgeId,
                      int number)
{
    auto title = rawTitle.trimmed();
    if (title.isEmpty())
    {
        title = u"cyex deck "_s + badgeId;
    }
    else if (!title.contains(u"cyex"_s, Qt::CaseInsensitive))
    {
        title = u"cyex deck "_s + title;
    }
    if (number > 0)
    {
        title += u" #"_s + QString::number(number);
    }
    return title.toHtmlEscaped();
}

EmotePtr buildEmote(const QString &id, const QString &tooltip,
                    const ResolvedImages &imgs)
{
    if (id.isEmpty() || !imgs.valid())
    {
        return nullptr;
    }
    return std::make_shared<const Emote>(Emote{
        .name = EmoteName{u"cyexdeck:"_s + id},
        .images =
            ImageSet{
                Image::fromUrl(Url{imgs.img1}, 1.0, BADGE_BASE_SIZE),
                Image::fromUrl(Url{imgs.img2}, 0.5, BADGE_BASE_SIZE * 2),
                Image::fromUrl(Url{imgs.img4}, 0.25, BADGE_BASE_SIZE * 4),
            },
        .tooltip = Tooltip{tooltip},
        .homePage = Url{u"https://cyex.tv"_s},
        .id = EmoteId{id},
    });
}

}  // namespace

EmotePtr CyexDeckBadges::makeBadgeFromGraphQL(const QJsonObject &deckBadgeObj)
{
    const auto id = deckBadgeObj.value(u"id"_s).toString().trimmed();
    if (id.isEmpty())
    {
        return nullptr;
    }
    auto imgs = parseGraphQLSizeArray(
        deckBadgeObj.value(u"animatedImages"_s).toArray());
    if (!imgs.valid())
    {
        imgs = parseGraphQLSizeArray(deckBadgeObj.value(u"images"_s).toArray());
    }
    if (!imgs.valid())
    {
        return nullptr;
    }
    const int number = deckBadgeObj.value(u"number"_s).toInt();
    const auto tip =
        formatTooltip(deckBadgeObj.value(u"title"_s).toString(), id, number);
    return buildEmote(id, tip, imgs);
}

EmotePtr CyexDeckBadges::makePlusBadgeFromGraphQL(const QJsonArray &liveImages)
{
    const auto imgs = parseGraphQLSizeArray(liveImages);
    if (!imgs.valid())
    {
        return nullptr;
    }
    return buildEmote(u"custom"_s, u"cyex Plus"_s, imgs);
}

void CyexDeckBadges::initialize()
{
    this->refreshTimer_.setInterval(REFRESH_INTERVAL);
    QObject::connect(&this->refreshTimer_, &QTimer::timeout, this, [this] {
        if (getSettings()->showBadgesCyexDeck)
        {
            this->load();
        }
    });
    this->refreshTimer_.start();

    getSettings()->showBadgesCyexDeck.connect(
        [this](bool enabled, const auto &) {
            if (!enabled)
            {
                return;
            }
            if (!this->initialized_)
            {
                QTimer::singleShot(4100, this, [this] {
                    if (getSettings()->showBadgesCyexDeck)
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

std::vector<EmotePtr> CyexDeckBadges::getBadges(const QString &userID) const
{
    if (!getSettings()->showBadgesCyexDeck || !validUserId(userID))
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

void CyexDeckBadges::setUserBadges(const QString &userID,
                                   std::vector<EmotePtr> badges)
{
    if (!validUserId(userID))
    {
        return;
    }
    {
        std::unique_lock lock(this->mutex_);
        this->localOverrides_[userID] = LocalOverride{
            .badges = badges,
            .expiresAt = std::chrono::steady_clock::now() + LOCAL_OVERRIDE_TTL,
        };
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

bool CyexDeckBadges::applyCatalog(const QByteArray &payload)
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

    std::unordered_map<QString, CatalogEntry> nextCatalog;
    for (const auto &val : badgesVal.toArray())
    {
        if (!val.isObject())
        {
            continue;
        }
        const auto obj = val.toObject();
        const auto id = obj.value(u"id"_s).toString().trimmed();
        if (id.isEmpty())
        {
            continue;
        }
        auto title = obj.value(u"name"_s).toString().trimmed();
        if (title.isEmpty())
        {
            title = obj.value(u"tooltip"_s).toString().trimmed();
        }
        ResolvedImages imgs;
        if (obj.value(u"image"_s).isObject())
        {
            imgs = parseDeckImageObject(obj.value(u"image"_s).toObject());
        }
        nextCatalog.emplace(id, CatalogEntry{
                                    .title = title,
                                    .img1 = imgs.img1,
                                    .img2 = imgs.img2,
                                    .img4 = imgs.img4,
                                });
    }

    std::unique_lock lock(this->mutex_);
    this->catalog_.swap(nextCatalog);
    return true;
}

bool CyexDeckBadges::applyUsers(const QByteArray &payload)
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
    const auto usersVal = document.object().value(u"users"_s);
    if (!usersVal.isArray())
    {
        return false;
    }

    std::unordered_map<QString, CatalogEntry> catalogCopy;
    {
        std::shared_lock lock(this->mutex_);
        catalogCopy = this->catalog_;
    }

    std::unordered_map<QString, std::vector<EmotePtr>> nextUsers;
    for (const auto &rowVal : usersVal.toArray())
    {
        if (!rowVal.isObject())
        {
            continue;
        }
        const auto row = rowVal.toObject();
        const auto uid = row.value(u"platform_user_id"_s).toString().trimmed();
        if (!validUserId(uid))
        {
            continue;
        }

        std::vector<EmotePtr> emotes;
        for (const auto &badgeVal : row.value(u"badges"_s).toArray())
        {
            if (!badgeVal.isObject())
            {
                continue;
            }
            const auto bObj = badgeVal.toObject();
            const auto badgeId = bObj.value(u"badge_id"_s).toString().trimmed();
            if (badgeId.isEmpty())
            {
                continue;
            }

            ResolvedImages imgs;
            if (bObj.value(u"image"_s).isObject())
            {
                imgs = parseDeckImageObject(bObj.value(u"image"_s).toObject());
            }

            QString rawTitle;
            if (const auto catIt = catalogCopy.find(badgeId);
                catIt != catalogCopy.end())
            {
                rawTitle = catIt->second.title;
                if (!imgs.valid())
                {
                    imgs = {
                        .img1 = catIt->second.img1,
                        .img2 = catIt->second.img2,
                        .img4 = catIt->second.img4,
                    };
                }
            }
            if (!imgs.valid())
            {
                continue;
            }

            const int number = bObj.value(u"number"_s).toInt();
            const auto tip = formatTooltip(rawTitle, badgeId, number);
            const auto emoteId = number > 0
                                     ? badgeId + u":"_s + QString::number(number)
                                     : badgeId;
            if (auto emote = buildEmote(emoteId, tip, imgs))
            {
                emotes.push_back(std::move(emote));
            }
        }

        if (!emotes.empty())
        {
            nextUsers.emplace(uid, std::move(emotes));
        }
    }

    const auto now = std::chrono::steady_clock::now();
    std::size_t count = 0;
    {
        std::unique_lock lock(this->mutex_);
        for (auto it = this->localOverrides_.begin();
             it != this->localOverrides_.end();)
        {
            if (now >= it->second.expiresAt)
            {
                it = this->localOverrides_.erase(it);
                continue;
            }
            const auto srvIt = nextUsers.find(it->first);
            const bool matchesServer =
                (srvIt == nextUsers.end() && it->second.badges.empty()) ||
                (srvIt != nextUsers.end() &&
                 sameBadgeIds(srvIt->second, it->second.badges));
            if (matchesServer)
            {
                it = this->localOverrides_.erase(it);
                continue;
            }
            if (it->second.badges.empty())
            {
                nextUsers.erase(it->first);
            }
            else
            {
                nextUsers[it->first] = it->second.badges;
            }
            ++it;
        }
        count = nextUsers.size();
        this->users_.swap(nextUsers);
    }

    qCDebug(chatterinoApp) << "[CyexDeck] Loaded badges for" << count
                           << "users";
    return true;
}

void CyexDeckBadges::finishCallbacks(bool success)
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

void CyexDeckBadges::reload(const std::function<void(bool)> &onDone)
{
    {
        std::unique_lock lock(this->mutex_);
        this->localOverrides_.clear();
        this->usersEtag_.clear();
    }
    this->load(onDone);
}

void CyexDeckBadges::load(const std::function<void(bool)> &onDone)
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

    NetworkRequest(QUrl(QString::fromLatin1(CATALOG_URL)))
        .header("Accept", "application/json")
        .timeout(15000)
        .caller(this)
        .onSuccess([this](const NetworkResult &result) {
            if (!this->applyCatalog(result.getData()))
            {
                qCWarning(chatterinoApp)
                    << "[CyexDeck] Ignoring invalid catalog payload.";
                this->finishCallbacks(false);
                return;
            }
            this->fetchUsers();
        })
        .onError([this](const NetworkResult &result) {
            qCWarning(chatterinoApp)
                << "[CyexDeck] Catalog request failed:" << result.formatError();
            this->finishCallbacks(false);
        })
        .execute();
}

void CyexDeckBadges::fetchUsers()
{
    auto request = NetworkRequest(QUrl(QString::fromLatin1(USERS_URL)))
                       .header("Accept", "application/json")
                       .timeout(15000)
                       .caller(this);
    {
        std::shared_lock lock(this->mutex_);
        if (!this->usersEtag_.isEmpty())
        {
            request =
                std::move(request).header("If-None-Match", this->usersEtag_);
        }
    }

    std::move(request)
        .onSuccess([this](const NetworkResult &result) {
            if (result.status() == 304)
            {
                this->finishCallbacks(true);
                return;
            }

            if (!this->applyUsers(result.getData()))
            {
                qCWarning(chatterinoApp)
                    << "[CyexDeck] Ignoring invalid users payload.";
                this->finishCallbacks(false);
                return;
            }

            {
                std::unique_lock lock(this->mutex_);
                if (!result.etag().isEmpty())
                {
                    this->usersEtag_ = result.etag();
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
                << "[CyexDeck] Users request failed:" << result.formatError();
            this->finishCallbacks(false);
        })
        .execute();
}

}  // namespace chatterino
