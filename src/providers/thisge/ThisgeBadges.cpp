// SPDX-FileCopyrightText: 2026 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#include "providers/thisge/ThisgeBadges.hpp"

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
#include <QNetworkRequest>
#include <QUrl>

#include <chrono>
#include <mutex>

namespace chatterino {

using namespace chatterino::literals;
using namespace std::chrono_literals;

namespace {

constexpr auto BADGES_URL = "https://api.thisge.app/badges/active-map";
constexpr qsizetype MAX_PAYLOAD_SIZE = 4 * 1024 * 1024;
constexpr auto REFRESH_INTERVAL = 5min;
constexpr QSize BADGE_BASE_SIZE(18, 18);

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
    return host == u"thisge.app"_s || host == u"cdn.thisge.app"_s;
}

}  // namespace

EmotePtr ThisgeBadges::makeBadge(const QString &id, const QString &name,
                                 const QString &imageUrl)
{
    const auto cleanId = id.trimmed();
    auto cleanUrl = imageUrl.trimmed();
    if (cleanUrl.startsWith(u'/'))
    {
        cleanUrl = u"https://thisge.app"_s + cleanUrl;
    }
    if (cleanId.isEmpty() || cleanId.size() > 128 || !validImageUrl(cleanUrl))
    {
        return nullptr;
    }

    auto title = name.trimmed();
    if (title.isEmpty())
    {
        title = u"Thisge Badge"_s;
    }
    else if (!title.startsWith(u"thisge"_s, Qt::CaseInsensitive))
    {
        title = u"Thisge "_s + title;
    }

    const Url url{cleanUrl};
    return std::make_shared<const Emote>(Emote{
        .name = EmoteName{u"thisge:"_s + cleanId},
        .images =
            ImageSet{
                Image::fromAutoscaledUrl(url, BADGE_BASE_SIZE.width()),
                Image::fromUrl(url, 0.5, BADGE_BASE_SIZE * 2),
                Image::fromUrl(url, 0.25, BADGE_BASE_SIZE * 4),
            },
        .tooltip = Tooltip{title.toHtmlEscaped()},
        .homePage = Url{u"https://thisge.app/customize"_s},
        .id = EmoteId{cleanId},
    });
}

void ThisgeBadges::initialize()
{
    this->refreshTimer_.setInterval(REFRESH_INTERVAL);
    QObject::connect(&this->refreshTimer_, &QTimer::timeout, this, [this] {
        if (getSettings()->showBadgesThisge)
        {
            this->load();
        }
    });
    this->refreshTimer_.start();

    getSettings()->showBadgesThisge.connect(
        [this](bool enabled, const auto &) {
            if (!enabled)
            {
                return;
            }
            if (!this->initialized_)
            {
                QTimer::singleShot(4900, this, [this] {
                    if (getSettings()->showBadgesThisge)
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

std::optional<EmotePtr> ThisgeBadges::getBadge(const QString &loginName) const
{
    if (loginName.isEmpty())
    {
        return std::nullopt;
    }
    const auto lower = loginName.toLower();
    std::shared_lock lock(this->mutex_);
    if (const auto it = this->users_.find(lower); it != this->users_.end())
    {
        return it->second;
    }
    return std::nullopt;
}

QString ThisgeBadges::knownBadgeName(const QString &badgeId) const
{
    std::shared_lock lock(this->mutex_);
    if (const auto it = this->knownNames_.find(badgeId);
        it != this->knownNames_.end())
    {
        return it->second;
    }
    return {};
}

void ThisgeBadges::setUserBadge(const QString &loginName, EmotePtr badge)
{
    const auto lower = loginName.trimmed().toLower();
    if (lower.isEmpty())
    {
        return;
    }
    {
        std::unique_lock lock(this->mutex_);
        if (!badge)
        {
            this->users_.erase(lower);
        }
        else
        {
            this->users_[lower] = std::move(badge);
        }
    }
    WindowManager::notifyBadgesUpdated();
}

bool ThisgeBadges::applyPayload(const QByteArray &payload)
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
    if (!badgesVal.isObject())
    {
        return false;
    }

    const auto badgesObj = badgesVal.toObject();
    std::unordered_map<QString, EmotePtr> nextUsers;
    std::unordered_map<QString, QString> nextNames;

    for (auto it = badgesObj.constBegin(); it != badgesObj.constEnd(); ++it)
    {
        const auto login = it.key().trimmed().toLower();
        if (login.isEmpty() || !it.value().isObject())
        {
            continue;
        }
        const auto obj = it.value().toObject();
        const auto id = obj.value(u"id"_s).toString().trimmed();
        const auto name = obj.value(u"name"_s).toString().trimmed();
        const auto imageUrl = obj.value(u"imageUrl"_s).toString().trimmed();
        if (!id.isEmpty() && !name.isEmpty())
        {
            nextNames[id] = name;
        }
        if (auto emote = makeBadge(id, name, imageUrl))
        {
            nextUsers.emplace(login, std::move(emote));
        }
    }

    const auto count = nextUsers.size();
    {
        std::unique_lock lock(this->mutex_);
        this->users_.swap(nextUsers);
        for (auto &[id, name] : nextNames)
        {
            this->knownNames_[id] = std::move(name);
        }
    }

    qCDebug(chatterinoApp) << "[Thisge] Loaded badges for" << count << "users";
    return true;
}

void ThisgeBadges::finishCallbacks(bool success)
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

void ThisgeBadges::reload(const std::function<void(bool)> &onDone)
{
    {
        std::unique_lock lock(this->mutex_);
        this->etag_.clear();
    }
    this->load(onDone);
}

void ThisgeBadges::load(const std::function<void(bool)> &onDone)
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
                       .attribute(QNetworkRequest::CookieLoadControlAttribute,
                                  QNetworkRequest::Manual)
                       .attribute(QNetworkRequest::CookieSaveControlAttribute,
                                  QNetworkRequest::Manual)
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
                    << "[Thisge] Ignoring invalid badge feed.";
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
                << "[Thisge] Badge request failed:" << result.formatError();
            this->finishCallbacks(false);
        })
        .execute();
}

}  // namespace chatterino
