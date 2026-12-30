// SPDX-FileCopyrightText: 2026 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#include "providers/moddex/ModdexBadges.hpp"

#include "common/Literals.hpp"
#include "common/network/NetworkRequest.hpp"
#include "common/network/NetworkResult.hpp"
#include "common/QLogging.hpp"
#include "messages/Emote.hpp"
#include "messages/Image.hpp"
#include "messages/ImageSet.hpp"
#include "singletons/Settings.hpp"
#include "singletons/WindowManager.hpp"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QRandomGenerator>
#include <QUrl>

#include <algorithm>
#include <chrono>
#include <mutex>

namespace chatterino {

using namespace chatterino::literals;
using namespace std::chrono_literals;

namespace {

constexpr auto BADGES_URL = "https://api.moddex.tv/v1/chat-badges";
constexpr auto SOCKET_URL = "wss://ws.moddex.tv/";
constexpr auto IMAGE_HOST = "moddex.tv";
constexpr qsizetype MAX_PAYLOAD_SIZE = 4 * 1024 * 1024;
constexpr auto REFRESH_INTERVAL = 10min;
constexpr int SOCKET_RETRY_FIRST = 5 * 1000;
constexpr int SOCKET_RETRY_MAX = 5 * 60 * 1000;
constexpr std::size_t MAX_SOCKET_MESSAGE = 64 * 1024;
constexpr QSize BADGE_BASE_SIZE(18, 18);

constexpr auto SUBSCRIBE_FRAME =
    R"({"op":"SUBSCRIBE","d":{"topic":"chat_badges"}})";

/// Hands what the socket says to the badges on the GUI thread
class SocketListener : public WebSocketListener
{
public:
    SocketListener(QPointer<ModdexBadges> badges, quint64 generation)
        : badges_(std::move(badges))
        , generation_(generation)
    {
    }

    void onOpen() override
    {
        this->post([](ModdexBadges &badges, quint64 generation) {
            badges.socketOpened(generation);
        });
    }

    void onTextMessage(QByteArray data) override
    {
        this->post([data = std::move(data)](ModdexBadges &badges,
                                            quint64 generation) {
            badges.socketMessage(generation, data);
        });
    }

    void onBinaryMessage(QByteArray /*data*/) override
    {
    }

    void onClose(std::unique_ptr<WebSocketListener> /*self*/) override
    {
        this->post([](ModdexBadges &badges, quint64 generation) {
            badges.socketClosed(generation);
        });
    }

private:
    void post(auto action)
    {
        QMetaObject::invokeMethod(
            QCoreApplication::instance(),
            [badges = this->badges_, generation = this->generation_,
             action = std::move(action)] {
                if (badges)
                {
                    action(*badges, generation);
                }
            },
            Qt::QueuedConnection);
    }

    QPointer<ModdexBadges> badges_;
    quint64 generation_;
};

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

EmotePtr makeBadge(const QJsonObject &obj)
{
    const auto slug = obj.value(u"slug"_s).toString();
    if (slug.isEmpty() || slug.size() > 128)
    {
        return nullptr;
    }

    const auto images = obj.value(u"images"_s).toObject();
    const auto img1 = images.value(u"1"_s).toString();
    if (!validImageUrl(img1))
    {
        return nullptr;
    }

    auto img2 = images.value(u"2"_s).toString();
    if (img2.isEmpty())
    {
        img2 = img1;
    }
    else if (!validImageUrl(img2))
    {
        return nullptr;
    }

    auto img4 = images.value(u"4"_s).toString();
    if (img4.isEmpty())
    {
        img4 = img2;
    }
    else if (!validImageUrl(img4))
    {
        return nullptr;
    }

    auto title = obj.value(u"name"_s).toString().trimmed();
    if (title.isEmpty())
    {
        title = slug;
    }
    const auto tooltip =
        (title.startsWith(u"moddex"_s, Qt::CaseInsensitive)
             ? title
             : u"Moddex "_s + title)
            .toHtmlEscaped();

    return std::make_shared<const Emote>(Emote{
        .name = EmoteName{u"moddex:"_s + slug},
        .images =
            ImageSet{
                Image::fromUrl(Url{img1}, 1.0, BADGE_BASE_SIZE),
                Image::fromUrl(Url{img2}, 0.5, BADGE_BASE_SIZE * 2),
                Image::fromUrl(Url{img4}, 0.25, BADGE_BASE_SIZE * 4),
            },
        .tooltip = Tooltip{tooltip},
        .homePage = Url{u"https://moddex.tv"_s},
        .id = EmoteId{slug},
    });
}

}  // namespace

void ModdexBadges::initialize()
{
    this->refreshTimer_.setInterval(REFRESH_INTERVAL);
    QObject::connect(&this->refreshTimer_, &QTimer::timeout, this, [this] {
        if (getSettings()->showBadgesModdex)
        {
            this->load();
        }
    });
    this->refreshTimer_.start();

    this->reconnectTimer_.setSingleShot(true);
    QObject::connect(&this->reconnectTimer_, &QTimer::timeout, this, [this] {
        this->connectSocket();
    });

    // When a dispatch names an unknown slug, re-fetch the roster shortly after
    this->changeTimer_.setSingleShot(true);
    QObject::connect(&this->changeTimer_, &QTimer::timeout, this, [this] {
        if (getSettings()->showBadgesModdex)
        {
            this->load();
        }
    });

    // Nothing is requested from Moddex while its badges are turned off
    getSettings()->showBadgesModdex.connect(
        [this](bool enabled, const auto &) {
            if (!enabled)
            {
                this->disconnectSocket();
                return;
            }
            if (!this->initialized_)
            {
                QTimer::singleShot(3500, this, [this] {
                    if (getSettings()->showBadgesModdex)
                    {
                        this->load();
                        this->connectSocket();
                    }
                });
            }
            else
            {
                this->load();
                this->connectSocket();
            }
        },
        this->signalHolder_);
    this->initialized_ = true;
}

ModdexBadges::~ModdexBadges()
{
    this->socket_.close();
}

EmotePtr ModdexBadges::makeBadgeFromSlug(const QString &slug,
                                         const QString &name, bool animated)
{
    if (slug.isEmpty() || slug.size() > 128)
    {
        return nullptr;
    }
    const auto folder =
        animated ? slug + QStringLiteral("-animated") : slug;
    const auto base =
        QStringLiteral("https://moddex.tv/badges/%1").arg(folder);
    const auto img1 = base + QStringLiteral("/1x.webp");
    const auto img2 = base + QStringLiteral("/2x.webp");
    const auto img4 = base + QStringLiteral("/4x.webp");
    auto title = name.trimmed();
    if (title.isEmpty())
    {
        title = slug;
    }
    const auto tooltip =
        (title.startsWith(u"moddex"_s, Qt::CaseInsensitive)
             ? title
             : u"Moddex "_s + title)
            .toHtmlEscaped();

    return std::make_shared<const Emote>(Emote{
        .name = EmoteName{u"moddex:"_s + slug},
        .images =
            ImageSet{
                Image::fromUrl(Url{img1}, 1.0, BADGE_BASE_SIZE),
                Image::fromUrl(Url{img2}, 0.5, BADGE_BASE_SIZE * 2),
                Image::fromUrl(Url{img4}, 0.25, BADGE_BASE_SIZE * 4),
            },
        .tooltip = Tooltip{tooltip},
        .homePage = Url{u"https://moddex.tv"_s},
        .id = EmoteId{slug},
    });
}

std::optional<EmotePtr> ModdexBadges::getBadge(const QString &userID) const
{
    if (!getSettings()->showBadgesModdex)
    {
        return std::nullopt;
    }
    std::shared_lock lock(this->mutex_);
    const auto found = this->users_.find(userID);
    if (found == this->users_.end())
    {
        return std::nullopt;
    }
    return found->second;
}

void ModdexBadges::setUserBadge(const QString &userID, const QString &slug,
                                EmotePtr emote)
{
    if (!validUserId(userID))
    {
        return;
    }
    const auto cleanSlug = slug.trimmed();
    {
        std::unique_lock lock(this->mutex_);
        if (!cleanSlug.isEmpty() && !emote)
        {
            if (const auto catIt = this->catalog_.find(cleanSlug);
                catIt != this->catalog_.end())
            {
                emote = catIt->second;
            }
        }
        this->localOverrides_[userID] = LocalOverride{
            .slug = cleanSlug,
            .emote = emote,
            .expiresAt = std::chrono::steady_clock::now() + 30s,
        };
        if (cleanSlug.isEmpty() || !emote)
        {
            this->users_.erase(userID);
        }
        else
        {
            this->users_.insert_or_assign(userID, std::move(emote));
        }
    }
    WindowManager::notifyBadgesUpdated(userID);
}

bool ModdexBadges::applyPayload(const QByteArray &payload)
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

    std::unordered_map<QString, EmotePtr> catalog;
    std::unordered_map<QString, EmotePtr> users;

    const auto array = document.array();
    for (const auto &value : array)
    {
        if (!value.isObject())
        {
            continue;
        }
        const auto obj = value.toObject();
        auto badge = makeBadge(obj);
        if (!badge)
        {
            continue;
        }

        const auto slug = obj.value(u"slug"_s).toString();
        catalog.emplace(slug, badge);

        const auto userList = obj.value(u"users"_s).toArray();
        for (const auto &userValue : userList)
        {
            const auto userId = userValue.toString();
            if (!validUserId(userId))
            {
                continue;
            }
            users.insert_or_assign(userId, badge);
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
            const auto srvIt = users.find(it->first);
            const QString srvSlug =
                srvIt != users.end() && srvIt->second ? srvIt->second->id.string
                                                      : QString{};
            if (srvSlug == it->second.slug)
            {
                it = this->localOverrides_.erase(it);
                continue;
            }
            if (it->second.slug.isEmpty() || !it->second.emote)
            {
                users.erase(it->first);
            }
            else
            {
                users.insert_or_assign(it->first, it->second.emote);
            }
            ++it;
        }
        count = users.size();
        this->catalog_.swap(catalog);
        this->users_.swap(users);
    }

    qCDebug(chatterinoApp) << "[Moddex] Loaded badges for" << count << "users";
    return true;
}

void ModdexBadges::load(const std::function<void(bool)> &onDone)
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
                    << "[Moddex] Ignoring an invalid badge roster.";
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
                << "[Moddex] Badge request failed:" << result.formatError();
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

void ModdexBadges::connectSocket()
{
    if (!getSettings()->showBadgesModdex || this->socket_.isValid())
    {
        return;
    }
    if (!this->sockets_)
    {
        this->sockets_ =
            std::make_unique<WebSocketPool>(QStringLiteral("moddex"));
    }
    WebSocketOptions options;
    options.url = QUrl(QString::fromLatin1(SOCKET_URL));
    options.maxMessageBytes = MAX_SOCKET_MESSAGE;
    this->socket_ = this->sockets_->createSocket(
        std::move(options),
        std::make_unique<SocketListener>(this, ++this->socketGeneration_));
}

void ModdexBadges::disconnectSocket()
{
    this->reconnectTimer_.stop();
    this->changeTimer_.stop();
    ++this->socketGeneration_;
    this->socket_.close();
    this->socket_ = {};
}

void ModdexBadges::socketOpened(quint64 generation)
{
    if (generation != this->socketGeneration_)
    {
        return;
    }
    this->reconnectDelay_ = 0;
}

void ModdexBadges::socketMessage(quint64 generation, const QByteArray &data)
{
    if (generation != this->socketGeneration_)
    {
        return;
    }

    const auto doc = QJsonDocument::fromJson(data);
    if (!doc.isObject())
    {
        return;
    }
    const auto root = doc.object();
    const auto op = root.value(u"op"_s).toString();

    if (op == u"HELLO"_s)
    {
        if (this->socket_.isValid())
        {
            this->socket_.sendText(QByteArray(SUBSCRIBE_FRAME));
        }
        return;
    }

    if (op == u"SUBSCRIBED"_s)
    {
        const auto d = root.value(u"d"_s).toObject();
        if (d.value(u"topic"_s).toString() == u"chat_badges"_s)
        {
            this->load();
        }
        return;
    }

    if (op == u"DISPATCH"_s)
    {
        const auto d = root.value(u"d"_s).toObject();
        if (d.value(u"type"_s).toString() != u"chat_badge.changed"_s)
        {
            return;
        }
        const auto userId = d.value(u"userId"_s).toString();
        if (!validUserId(userId))
        {
            return;
        }
        const auto slugValue = d.value(u"slug"_s);
        if (slugValue.isNull() || slugValue.toString().isEmpty())
        {
            {
                std::unique_lock lock(this->mutex_);
                this->localOverrides_.erase(userId);
                this->users_.erase(userId);
            }
            WindowManager::notifyBadgesUpdated(userId);
            return;
        }

        const auto slug = slugValue.toString();
        bool found = false;
        {
            std::unique_lock lock(this->mutex_);
            this->localOverrides_.erase(userId);
            const auto badgeIt = this->catalog_.find(slug);
            if (badgeIt != this->catalog_.end())
            {
                this->users_.insert_or_assign(userId, badgeIt->second);
                found = true;
            }
            else
            {
                this->etag_.clear();
            }
        }
        if (found)
        {
            WindowManager::notifyBadgesUpdated(userId);
        }
        else if (!this->changeTimer_.isActive())
        {
            this->changeTimer_.start(
                int(QRandomGenerator::global()->bounded(100, 1201)));
        }
        return;
    }
}

void ModdexBadges::socketClosed(quint64 generation)
{
    if (generation != this->socketGeneration_)
    {
        return;
    }
    this->socket_ = {};
    if (!getSettings()->showBadgesModdex)
    {
        return;
    }
    this->reconnectDelay_ =
        this->reconnectDelay_ == 0
            ? SOCKET_RETRY_FIRST
            : std::min(this->reconnectDelay_ * 2, SOCKET_RETRY_MAX);
    this->reconnectTimer_.start(this->reconnectDelay_);
}

}  // namespace chatterino
