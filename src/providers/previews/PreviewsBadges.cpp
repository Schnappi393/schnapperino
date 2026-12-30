// SPDX-FileCopyrightText: 2026 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#include "providers/previews/PreviewsBadges.hpp"

#include "common/Literals.hpp"
#include "common/network/NetworkRequest.hpp"
#include "common/network/NetworkResult.hpp"
#include "common/QLogging.hpp"
#include "messages/Emote.hpp"
#include "messages/Image.hpp"
#include "messages/ImageSet.hpp"
#include "singletons/Settings.hpp"
#include "singletons/WindowManager.hpp"

#include <QCryptographicHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>
#include <QUuid>

#include <array>
#include <chrono>
#include <mutex>

namespace chatterino {

using namespace chatterino::literals;
using namespace std::chrono_literals;

namespace {

constexpr auto UPDATES_URL = "https://previews-app.com/subs/get-updates-v6/";
constexpr qsizetype MAX_PAYLOAD_SIZE = 4 * 1024 * 1024;
constexpr auto REFRESH_INTERVAL = 30min;
constexpr QSize BADGE_BASE_SIZE(18, 18);
constexpr std::array<int, 8> TIER_THRESHOLDS{0, 1, 3, 6, 12, 24, 36, 48};

int tierForMonths(int months)
{
    int tier = 0;
    for (int t : TIER_THRESHOLDS)
    {
        if (months >= t)
        {
            tier = t;
        }
        else
        {
            break;
        }
    }
    return tier;
}

bool validSha256Hex(const QString &key)
{
    if (key.size() != 64)
    {
        return false;
    }
    for (const QChar c : key)
    {
        const bool isHex = (c >= u'0' && c <= u'9') ||
                           (c >= u'a' && c <= u'f') ||
                           (c >= u'A' && c <= u'F');
        if (!isHex)
        {
            return false;
        }
    }
    return true;
}

EmotePtr makePreviewsBadge(int months)
{
    const int tier = tierForMonths(months);
    const auto imgUrl =
        QStringLiteral("https://previews-app.com/static/images/badge_m%1.webp")
            .arg(tier);
    const auto tooltip =
        months >= 1 ? QStringLiteral("Previews Subscriber · %1mo").arg(months)
                    : QStringLiteral("Previews Subscriber");
    const auto id = QStringLiteral("m%1").arg(tier);
    const Url url{imgUrl};
    return std::make_shared<const Emote>(Emote{
        .name = EmoteName{u"previews:"_s + id},
        .images =
            ImageSet{
                Image::fromAutoscaledUrl(url, BADGE_BASE_SIZE.width()),
                Image::fromUrl(url, 0.5, BADGE_BASE_SIZE * 2),
                Image::fromUrl(url, 0.25, BADGE_BASE_SIZE * 4),
            },
        .tooltip = Tooltip{tooltip.toHtmlEscaped()},
        .homePage = Url{u"https://previews-app.com/"_s},
        .id = EmoteId{id},
    });
}

void parsePlatformMap(const QJsonObject &obj,
                      std::unordered_map<QString, int> &out)
{
    for (auto it = obj.begin(); it != obj.end(); ++it)
    {
        const auto key = it.key().trimmed().toLower();
        if (!validSha256Hex(key))
        {
            continue;
        }
        const int months = it.value().toInt(-1);
        if (months < 0)
        {
            continue;
        }
        out.emplace(key, months);
    }
}

}  // namespace

void PreviewsBadges::initialize()
{
    this->clientUuid_ = QUuid::createUuid().toString(QUuid::WithoutBraces);
    this->refreshTimer_.setInterval(REFRESH_INTERVAL);
    QObject::connect(&this->refreshTimer_, &QTimer::timeout, this, [this] {
        if (getSettings()->showBadgesPreviews)
        {
            this->load();
        }
    });
    this->refreshTimer_.start();

    getSettings()->showBadgesPreviews.connect(
        [this](bool enabled, const auto &) {
            if (!enabled)
            {
                return;
            }
            if (!this->initialized_)
            {
                QTimer::singleShot(5300, this, [this] {
                    if (getSettings()->showBadgesPreviews)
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

std::optional<EmotePtr> PreviewsBadges::lookup(
    const std::unordered_map<QString, int> &map, const QString &loginName) const
{
    const auto normalized = loginName.trimmed().toLower();
    if (normalized.isEmpty())
    {
        return std::nullopt;
    }

    const auto hashHex = QString::fromLatin1(
        QCryptographicHash::hash(normalized.toUtf8(),
                                 QCryptographicHash::Sha256)
            .toHex());

    std::shared_lock lock(this->mutex_);
    const auto it = map.find(hashHex);
    if (it == map.end())
    {
        return std::nullopt;
    }
    const int months = it->second;
    if (const auto cacheIt = this->emoteCache_.find(months);
        cacheIt != this->emoteCache_.end())
    {
        return cacheIt->second;
    }
    lock.unlock();

    std::unique_lock wlock(this->mutex_);
    auto &entry = this->emoteCache_[months];
    if (!entry)
    {
        entry = makePreviewsBadge(months);
    }
    return entry;
}

std::optional<EmotePtr> PreviewsBadges::getBadge(const QString &loginName) const
{
    if (!getSettings()->showBadgesPreviews)
    {
        return std::nullopt;
    }
    return this->lookup(this->twitchUsers_, loginName);
}

std::optional<EmotePtr> PreviewsBadges::getKickBadge(
    const QString &loginName) const
{
    if (!getSettings()->showBadgesPreviews)
    {
        return std::nullopt;
    }
    return this->lookup(this->kickUsers_, loginName);
}

bool PreviewsBadges::applyPayload(const QByteArray &payload)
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

    const auto subsOuter = document.object().value(u"subs"_s);
    if (!subsOuter.isObject())
    {
        return false;
    }
    const auto subsMap = subsOuter.toObject().value(u"subs"_s);
    if (!subsMap.isObject())
    {
        return false;
    }

    std::unordered_map<QString, int> nextTwitch;
    std::unordered_map<QString, int> nextKick;
    const auto platforms = subsMap.toObject();
    if (platforms.value(u"ttv"_s).isObject())
    {
        parsePlatformMap(platforms.value(u"ttv"_s).toObject(), nextTwitch);
    }
    if (platforms.value(u"kick"_s).isObject())
    {
        parsePlatformMap(platforms.value(u"kick"_s).toObject(), nextKick);
    }

    const auto ttvCount = nextTwitch.size();
    const auto kickCount = nextKick.size();
    {
        std::unique_lock lock(this->mutex_);
        this->twitchUsers_.swap(nextTwitch);
        this->kickUsers_.swap(nextKick);
    }

    qCDebug(chatterinoApp) << "[Previews] Loaded" << ttvCount << "Twitch and"
                           << kickCount << "Kick subscribers";
    return true;
}

void PreviewsBadges::finishCallbacks(bool success)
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

void PreviewsBadges::reload(const std::function<void(bool)> &onDone)
{
    this->load(onDone);
}

void PreviewsBadges::load(const std::function<void(bool)> &onDone)
{
    QString uuid;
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
        uuid = this->clientUuid_;
    }

    if (uuid.isEmpty())
    {
        uuid = QUuid::createUuid().toString(QUuid::WithoutBraces);
        std::unique_lock lock(this->mutex_);
        this->clientUuid_ = uuid;
    }

    const QJsonObject body{
        {u"u"_s, uuid},
        {u"w"_s, u"ff"_s},
        {u"v"_s, u"20.2"_s},
        {u"s"_s, 0},
        {u"it"_s, u"normal"_s},
    };

    NetworkRequest(QUrl(QString::fromLatin1(UPDATES_URL)),
                   NetworkRequestType::Post)
        .json(body)
        .header("Accept", "application/json")
        .timeout(15000)
        .caller(this)
        .onSuccess([this](const NetworkResult &result) {
            if (!this->applyPayload(result.getData()))
            {
                qCWarning(chatterinoApp)
                    << "[Previews] Ignoring an invalid updates payload.";
                this->finishCallbacks(false);
                return;
            }

            WindowManager::notifyBadgesUpdated();
            this->finishCallbacks(true);
        })
        .onError([this](const NetworkResult &result) {
            qCWarning(chatterinoApp)
                << "[Previews] Updates request failed:" << result.formatError();
            this->finishCallbacks(false);
        })
        .execute();
}

}  // namespace chatterino
