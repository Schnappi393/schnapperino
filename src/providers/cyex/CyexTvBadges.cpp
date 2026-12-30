// SPDX-FileCopyrightText: 2026 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#include "providers/cyex/CyexTvBadges.hpp"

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
#include <QMetaObject>
#include <QUrl>
#include <QUrlQuery>

#include <algorithm>
#include <chrono>
#include <mutex>

namespace chatterino {

using namespace chatterino::literals;
using namespace std::chrono_literals;

namespace {

constexpr auto COSMETICS_URL = "https://api.cyex.tv/v1/cosmetics";
constexpr auto USERS_URL = "https://api.cyex.tv/v1/cosmetics/users";
constexpr qsizetype MAX_PAYLOAD_SIZE = 16 * 1024 * 1024;
constexpr auto CATALOG_REFRESH_INTERVAL = 15min;
constexpr auto USER_CACHE_TTL = 60s;
constexpr auto LOCAL_PIN_TTL = 90s;
constexpr std::size_t MAX_CACHED_USERS = 5000;
constexpr std::size_t MAX_BATCH_IDS = 100;
constexpr int FLUSH_DELAY_MS = 150;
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
    return host == u"cdn.cyex.tv"_s || host == u"api.cyex.tv"_s;
}

bool validHostPrefix(const QString &value)
{
    const QUrl url(value, QUrl::StrictMode);
    if (value.isEmpty() || value.size() > 1024 || !url.isValid() ||
        url.scheme() != u"https"_s || !url.userInfo().isEmpty() ||
        url.port(-1) != -1 || url.hasFragment() || url.hasQuery())
    {
        return false;
    }
    const auto host = url.host();
    return host == u"cdn.cyex.tv"_s || host == u"api.cyex.tv"_s;
}

struct PicEntry {
    int scale = 0;
    QString url;
};

QString pickBestScale(const std::vector<PicEntry> &pics, int targetScale)
{
    if (pics.empty())
    {
        return {};
    }
    const PicEntry *best = nullptr;
    for (const auto &p : pics)
    {
        if (p.scale <= targetScale && (!best || p.scale > best->scale))
        {
            best = &p;
        }
    }
    if (best)
    {
        return best->url;
    }
    // Fallback to smallest available
    for (const auto &p : pics)
    {
        if (!best || p.scale < best->scale)
        {
            best = &p;
        }
    }
    return best ? best->url : QString{};
}

QString formatCyexTooltip(const QString &name, const QString &tooltip)
{
    auto text = name.trimmed();
    if (text.isEmpty())
    {
        text = tooltip.trimmed();
    }
    if (text.isEmpty())
    {
        text = u"cyex.tv badge"_s;
    }
    if (!text.startsWith(u"cyex"_s, Qt::CaseInsensitive))
    {
        text = u"cyex.tv "_s + text;
    }
    return text.toHtmlEscaped();
}

EmotePtr parseCatalogBadge(const QJsonObject &obj, bool graphQlShape)
{
    const auto id = obj.value(u"id"_s).toString().trimmed();
    if (id.isEmpty() || id.size() > 64)
    {
        return nullptr;
    }

    const auto imageObj = obj.value(u"image"_s).toObject();
    const auto hostPrefix = imageObj.value(u"host"_s).toString().trimmed();
    const auto filesArr = imageObj.value(u"files"_s).toArray();

    std::vector<PicEntry> animatedPics;
    std::vector<PicEntry> staticPics;

    for (const auto &val : filesArr)
    {
        if (!val.isObject())
        {
            continue;
        }
        const auto f = val.toObject();
        const auto fileName = f.value(u"name"_s).toString().trimmed();
        if (fileName.isEmpty() || fileName.contains(u".."))
        {
            continue;
        }

        const auto format = f.value(u"format"_s).toString().toLower();
        if (!format.isEmpty() && format != u"webp"_s)
        {
            continue;
        }
        if (format.isEmpty() && !fileName.endsWith(u".webp"_s, Qt::CaseInsensitive))
        {
            continue;
        }

        QString url;
        if (graphQlShape)
        {
            if (!validHostPrefix(hostPrefix))
            {
                continue;
            }
            auto base = hostPrefix;
            while (base.endsWith(u'/'))
            {
                base.chop(1);
            }
            url = base + u'/' + fileName;
        }
        else
        {
            url = f.value(u"url"_s).toString().trimmed();
            if (url.isEmpty() && validHostPrefix(hostPrefix))
            {
                auto base = hostPrefix;
                while (base.endsWith(u'/'))
                {
                    base.chop(1);
                }
                url = base + u'/' + fileName;
            }
        }
        if (!validImageUrl(url))
        {
            continue;
        }

        int scale = f.value(u"scale"_s).toInt();
        if (scale <= 0)
        {
            if (fileName.startsWith(u"1x"_s))
            {
                scale = 1;
            }
            else if (fileName.startsWith(u"2x"_s))
            {
                scale = 2;
            }
            else if (fileName.startsWith(u"3x"_s))
            {
                scale = 3;
            }
            else if (fileName.startsWith(u"4x"_s))
            {
                scale = 4;
            }
            else
            {
                const int w = f.value(u"width"_s).toInt();
                if (w > 0 && w <= 24)
                {
                    scale = 1;
                }
                else if (w > 24 && w <= 48)
                {
                    scale = 2;
                }
                else if (w > 48 && w <= 96)
                {
                    scale = 4;
                }
                else
                {
                    continue;
                }
            }
        }
        if (scale < 1 || scale > 4)
        {
            continue;
        }

        const bool isStatic = graphQlShape ? f.value(u"isStatic"_s).toBool()
                                           : f.value(u"is_static"_s).toBool();
        if (isStatic)
        {
            staticPics.push_back({.scale = scale, .url = std::move(url)});
        }
        else
        {
            animatedPics.push_back({.scale = scale, .url = std::move(url)});
        }
    }

    const auto &chosen = animatedPics.empty() ? staticPics : animatedPics;
    if (chosen.empty())
    {
        return nullptr;
    }

    const auto img1 = pickBestScale(chosen, 1);
    const auto img2 = pickBestScale(chosen, 2);
    const auto img4 = pickBestScale(chosen, 4);
    if (img1.isEmpty())
    {
        return nullptr;
    }

    const auto tip = formatCyexTooltip(obj.value(u"name"_s).toString(),
                                       obj.value(u"tooltip"_s).toString());

    return std::make_shared<const Emote>(Emote{
        .name = EmoteName{u"cyextv:"_s + id},
        .images =
            ImageSet{
                Image::fromUrl(Url{img1}, 1.0, BADGE_BASE_SIZE),
                Image::fromUrl(Url{img2.isEmpty() ? img1 : img2}, 0.5,
                               BADGE_BASE_SIZE * 2),
                Image::fromUrl(Url{img4.isEmpty() ? img2 : img4}, 0.25,
                               BADGE_BASE_SIZE * 4),
            },
        .tooltip = Tooltip{tip},
        .homePage = Url{u"https://cyex.tv"_s},
        .id = EmoteId{id},
    });
}

}  // namespace

EmotePtr CyexTvBadges::makeBadgeFromGraphQL(const QJsonObject &badgeObj)
{
    return parseCatalogBadge(badgeObj, true);
}

void CyexTvBadges::initialize()
{
    this->refreshTimer_.setInterval(CATALOG_REFRESH_INTERVAL);
    QObject::connect(&this->refreshTimer_, &QTimer::timeout, this, [this] {
        if (getSettings()->showBadgesCyexTv)
        {
            this->load();
        }
    });
    this->refreshTimer_.start();

    this->flushTimer_.setSingleShot(true);
    QObject::connect(&this->flushTimer_, &QTimer::timeout, this, [this] {
        this->flushPending();
    });

    getSettings()->showBadgesCyexTv.connect(
        [this](bool enabled, const auto &) {
            if (!enabled)
            {
                return;
            }
            if (!this->initialized_)
            {
                QTimer::singleShot(3900, this, [this] {
                    if (getSettings()->showBadgesCyexTv)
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

std::optional<EmotePtr> CyexTvBadges::getBadge(const QString &userID)
{
    if (!getSettings()->showBadgesCyexTv || !validUserId(userID))
    {
        return std::nullopt;
    }

    const auto now = std::chrono::steady_clock::now();
    bool needsFetch = false;
    std::optional<EmotePtr> result;

    {
        std::shared_lock lock(this->mutex_);
        if (const auto it = this->twitchUsers_.find(userID);
            it != this->twitchUsers_.end())
        {
            if (!it->second.badgeId.isEmpty())
            {
                if (const auto catIt = this->catalog_.find(it->second.badgeId);
                    catIt != this->catalog_.end())
                {
                    result = catIt->second;
                }
            }
            if (now - it->second.fetchedAt >= USER_CACHE_TTL)
            {
                needsFetch = true;
            }
        }
        else
        {
            needsFetch = true;
        }
    }

    if (needsFetch)
    {
        bool scheduled = false;
        {
            std::lock_guard lock(this->pendingMutex_);
            if (!this->inFlightTwitch_.contains(userID) &&
                this->pendingTwitch_.insert(userID).second)
            {
                scheduled = true;
            }
        }
        if (scheduled)
        {
            this->scheduleFlush();
        }
    }

    return result;
}

std::optional<EmotePtr> CyexTvBadges::getKickBadge(uint64_t kickID)
{
    if (!getSettings()->showBadgesCyexTv || kickID == 0)
    {
        return std::nullopt;
    }

    const auto idStr = QString::number(kickID);
    const auto now = std::chrono::steady_clock::now();
    bool needsFetch = false;
    std::optional<EmotePtr> result;

    {
        std::shared_lock lock(this->mutex_);
        if (const auto it = this->kickUsers_.find(idStr);
            it != this->kickUsers_.end())
        {
            if (!it->second.badgeId.isEmpty())
            {
                if (const auto catIt = this->catalog_.find(it->second.badgeId);
                    catIt != this->catalog_.end())
                {
                    result = catIt->second;
                }
            }
            if (now - it->second.fetchedAt >= USER_CACHE_TTL)
            {
                needsFetch = true;
            }
        }
        else
        {
            needsFetch = true;
        }
    }

    if (needsFetch)
    {
        bool scheduled = false;
        {
            std::lock_guard lock(this->pendingMutex_);
            if (!this->inFlightKick_.contains(idStr) &&
                this->pendingKick_.insert(idStr).second)
            {
                scheduled = true;
            }
        }
        if (scheduled)
        {
            this->scheduleFlush();
        }
    }

    return result;
}

void CyexTvBadges::setUserBadge(const QString &userID,
                                const std::optional<QString> &badgeId,
                                EmotePtr fallbackEmote)
{
    if (!validUserId(userID))
    {
        return;
    }

    const auto now = std::chrono::steady_clock::now();
    {
        std::unique_lock lock(this->mutex_);
        if (badgeId && !badgeId->isEmpty())
        {
            if (fallbackEmote)
            {
                this->catalog_[*badgeId] = std::move(fallbackEmote);
            }
            this->twitchUsers_[userID] = CachedUser{
                .badgeId = *badgeId,
                .fetchedAt = now,
                .pinnedUntil = now + LOCAL_PIN_TTL,
            };
        }
        else
        {
            this->twitchUsers_[userID] = CachedUser{
                .badgeId = {},
                .fetchedAt = now,
                .pinnedUntil = now + LOCAL_PIN_TTL,
            };
        }
        this->trimCacheLocked(this->twitchUsers_);
    }

    WindowManager::notifyBadgesUpdated(userID);
}

void CyexTvBadges::scheduleFlush()
{
    QMetaObject::invokeMethod(
        this,
        [this] {
            if (!this->flushTimer_.isActive())
            {
                this->flushTimer_.start(FLUSH_DELAY_MS);
            }
        },
        Qt::QueuedConnection);
}

void CyexTvBadges::flushPending()
{
    if (!getSettings()->showBadgesCyexTv)
    {
        std::lock_guard lock(this->pendingMutex_);
        this->pendingTwitch_.clear();
        this->pendingKick_.clear();
        return;
    }

    auto drainBatch = [](std::unordered_set<QString> &pending,
                         std::unordered_set<QString> &inFlight) {
        std::vector<QString> batch;
        batch.reserve(std::min(pending.size(), MAX_BATCH_IDS));
        while (!pending.empty() && batch.size() < MAX_BATCH_IDS)
        {
            auto it = pending.begin();
            inFlight.insert(*it);
            batch.push_back(*it);
            pending.erase(it);
        }
        return batch;
    };

    std::vector<QString> twitchBatch;
    std::vector<QString> kickBatch;
    bool moreRemaining = false;
    {
        std::lock_guard lock(this->pendingMutex_);
        twitchBatch = drainBatch(this->pendingTwitch_, this->inFlightTwitch_);
        kickBatch = drainBatch(this->pendingKick_, this->inFlightKick_);
        moreRemaining =
            !this->pendingTwitch_.empty() || !this->pendingKick_.empty();
    }

    if (!twitchBatch.empty())
    {
        this->lookupBatch(u"twitch"_s, std::move(twitchBatch));
    }
    if (!kickBatch.empty())
    {
        this->lookupBatch(u"kick"_s, std::move(kickBatch));
    }
    if (moreRemaining)
    {
        this->scheduleFlush();
    }
}

void CyexTvBadges::lookupBatch(const QString &platform,
                               std::vector<QString> ids)
{
    QStringList idList;
    idList.reserve(static_cast<qsizetype>(ids.size()));
    for (const auto &id : ids)
    {
        idList.append(id);
    }

    QUrl url(QString::fromLatin1(USERS_URL));
    QUrlQuery query;
    query.addQueryItem(u"platform"_s, platform);
    query.addQueryItem(u"ids"_s, idList.join(u','));
    url.setQuery(query);

    const bool isKick = (platform == u"kick"_s);

    NetworkRequest(url)
        .header("Accept", "application/json")
        .timeout(15000)
        .caller(this)
        .onSuccess([this, ids, isKick](const NetworkResult &result) {
            const auto root = result.parseJson();
            const auto usersArr = root.value(u"users"_s).toArray();

            std::unordered_map<QString, QString> found;
            for (const auto &val : usersArr)
            {
                if (!val.isObject())
                {
                    continue;
                }
                const auto obj = val.toObject();
                const auto uid =
                    obj.value(u"platform_user_id"_s).toString().trimmed();
                if (!validUserId(uid))
                {
                    continue;
                }
                const auto bid = obj.value(u"badge_id"_s).toString().trimmed();
                if (!bid.isEmpty())
                {
                    found.emplace(uid, bid);
                }
            }

            std::vector<QString> changed;
            const auto now = std::chrono::steady_clock::now();
            {
                std::unique_lock lock(this->mutex_);
                auto &cache = isKick ? this->kickUsers_ : this->twitchUsers_;
                for (const auto &id : ids)
                {
                    const auto foundIt = found.find(id);
                    const QString nextBadge =
                        foundIt != found.end() ? foundIt->second : QString{};
                    const auto prevIt = cache.find(id);
                    const bool isPinned =
                        prevIt != cache.end() && now < prevIt->second.pinnedUntil;
                    if (isPinned)
                    {
                        if (nextBadge == prevIt->second.badgeId)
                        {
                            prevIt->second.pinnedUntil = {};
                            prevIt->second.fetchedAt = now;
                        }
                        continue;
                    }
                    const QString prevBadge =
                        prevIt != cache.end() ? prevIt->second.badgeId
                                              : QString{};
                    if (prevBadge != nextBadge)
                    {
                        changed.push_back(id);
                    }
                    cache[id] = CachedUser{
                        .badgeId = nextBadge,
                        .fetchedAt = now,
                    };
                }
                this->trimCacheLocked(cache);
            }

            if (!changed.empty())
            {
                WindowManager::notifyBadgesUpdated();
            }
        })
        .onError([isKick](const NetworkResult &result) {
            qCWarning(chatterinoApp)
                << "[CyexTV] User lookup failed ("
                << (isKick ? "kick" : "twitch") << "):" << result.formatError();
        })
        .finally([this, ids, isKick] {
            std::lock_guard lock(this->pendingMutex_);
            auto &inFlight =
                isKick ? this->inFlightKick_ : this->inFlightTwitch_;
            for (const auto &id : ids)
            {
                inFlight.erase(id);
            }
        })
        .execute();
}

void CyexTvBadges::trimCacheLocked(
    std::unordered_map<QString, CachedUser> &cache)
{
    if (cache.size() <= MAX_CACHED_USERS)
    {
        return;
    }

    std::vector<std::pair<QString, std::chrono::steady_clock::time_point>>
        entries;
    entries.reserve(cache.size());
    for (const auto &[id, user] : cache)
    {
        entries.emplace_back(id, user.fetchedAt);
    }
    std::ranges::sort(entries, [](const auto &a, const auto &b) {
        return a.second < b.second;
    });

    const auto toRemove = cache.size() - MAX_CACHED_USERS;
    for (std::size_t i = 0; i < toRemove; ++i)
    {
        cache.erase(entries[i].first);
    }
}

bool CyexTvBadges::applyCatalog(const QByteArray &payload)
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

    const auto badgesArr = document.object().value(u"badges"_s);
    if (!badgesArr.isArray())
    {
        return false;
    }

    std::unordered_map<QString, EmotePtr> nextCatalog;
    for (const auto &val : badgesArr.toArray())
    {
        if (!val.isObject())
        {
            continue;
        }
        if (auto emote = parseCatalogBadge(val.toObject(), false))
        {
            nextCatalog.emplace(emote->id.string, std::move(emote));
        }
    }

    const auto now = std::chrono::steady_clock::now();
    std::size_t count = 0;
    {
        std::unique_lock lock(this->mutex_);
        for (const auto &[_, user] : this->twitchUsers_)
        {
            if (now < user.pinnedUntil && !user.badgeId.isEmpty() &&
                !nextCatalog.contains(user.badgeId))
            {
                if (const auto oldIt = this->catalog_.find(user.badgeId);
                    oldIt != this->catalog_.end())
                {
                    nextCatalog.emplace(oldIt->first, oldIt->second);
                }
            }
        }
        count = nextCatalog.size();
        this->catalog_.swap(nextCatalog);
    }

    qCDebug(chatterinoApp) << "[CyexTV] Loaded" << count << "catalog badges";
    return true;
}

void CyexTvBadges::finishCatalogCallbacks(bool success)
{
    std::vector<std::function<void(bool)>> callbacks;
    {
        std::unique_lock lock(this->mutex_);
        this->catalogInFlight_ = false;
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

void CyexTvBadges::reload(const std::function<void(bool)> &onDone)
{
    {
        std::unique_lock lock(this->mutex_);
        this->etag_.clear();
        const auto expired =
            std::chrono::steady_clock::now() - USER_CACHE_TTL - 1s;
        for (auto &[_, user] : this->twitchUsers_)
        {
            user.fetchedAt = expired;
            user.pinnedUntil = {};
        }
        for (auto &[_, user] : this->kickUsers_)
        {
            user.fetchedAt = expired;
            user.pinnedUntil = {};
        }
    }
    this->load(onDone);
}

void CyexTvBadges::load(const std::function<void(bool)> &onDone)
{
    {
        std::unique_lock lock(this->mutex_);
        if (onDone)
        {
            this->pendingCallbacks_.push_back(onDone);
        }
        if (this->catalogInFlight_)
        {
            return;
        }
        this->catalogInFlight_ = true;
    }

    auto request = NetworkRequest(QUrl(QString::fromLatin1(COSMETICS_URL)))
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
                this->finishCatalogCallbacks(true);
                return;
            }

            if (!this->applyCatalog(result.getData()))
            {
                qCWarning(chatterinoApp)
                    << "[CyexTV] Ignoring an invalid cosmetics catalog.";
                this->finishCatalogCallbacks(false);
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
            this->finishCatalogCallbacks(true);
        })
        .onError([this](const NetworkResult &result) {
            if (result.status() == 304)
            {
                this->finishCatalogCallbacks(true);
                return;
            }
            qCWarning(chatterinoApp)
                << "[CyexTV] Catalog request failed:" << result.formatError();
            this->finishCatalogCallbacks(false);
        })
        .execute();
}

}  // namespace chatterino
