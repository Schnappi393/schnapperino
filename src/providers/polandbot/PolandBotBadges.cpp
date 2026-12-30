// SPDX-FileCopyrightText: 2026 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#include "providers/polandbot/PolandBotBadges.hpp"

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
#include <array>
#include <chrono>
#include <mutex>
#include <set>

namespace chatterino {

using namespace chatterino::literals;
using namespace std::chrono_literals;

namespace {

constexpr auto ROLES_URL = "https://devpoland.xyz/api/roles";
constexpr auto BADGES_BASE_URL = "https://devpoland.xyz/badges";
constexpr qsizetype MAX_PAYLOAD_SIZE = 2 * 1024 * 1024;
constexpr auto REFRESH_INTERVAL = 5min;
constexpr QSize BADGE_BASE_SIZE(18, 18);

struct CanonicalRole {
    QStringView slug;
    QStringView displayName;
    QStringView description;
};

constexpr std::array CANONICAL_ROLES{
    CanonicalRole{
        .slug = u"developer",
        .displayName = u"Developer",
        .description = u"hello, I made this thing :)",
    },
    CanonicalRole{
        .slug = u"admin",
        .displayName = u"Admin",
        .description =
            u"General user management, can run specific mod/streamer commands",
    },
    CanonicalRole{
        .slug = u"supporter",
        .displayName = u"Supporter",
        .description = u"Current ko-fi subscriber, or long term supporter",
    },
    CanonicalRole{
        .slug = u"artist",
        .displayName = u"Artist",
        .description = u"General art, for example the currently used logo",
    },
    CanonicalRole{
        .slug = u"gambler_top",
        .displayName = u"Top Gambler",
        .description = u"Top 5 in cases opened",
    },
    CanonicalRole{
        .slug = u"streamer_top",
        .displayName = u"Top Streamer",
        .description = u"Streamer which has the bot added in their channel, "
                       u"and currently has top 5 in cases opened channel-wide",
    },
    CanonicalRole{
        .slug = u"streamer",
        .displayName = u"Streamer",
        .description = u"Streamer which has the bot added in their channel",
    },
    CanonicalRole{
        .slug = u"contributor",
        .displayName = u"Contributor",
        .description =
            u"Helped in many decisions, or provided actual code support",
    },
};

bool validUserId(const QString &id)
{
    return !id.isEmpty() && id.size() <= 20 && id.front() != u'0' &&
           std::ranges::all_of(id, [](QChar c) {
               return c >= u'0' && c <= u'9';
           });
}

bool validRoleSlug(const QString &slug)
{
    return !slug.isEmpty() && slug.size() <= 64 &&
           std::ranges::all_of(slug, [](QChar c) {
               return (c >= u'A' && c <= u'Z') || (c >= u'a' && c <= u'z') ||
                      (c >= u'0' && c <= u'9') || c == u'_' || c == u'-';
           });
}

QString formatUnknownRoleName(const QString &slug)
{
    QString formatted = slug;
    formatted.replace(u'_', u' ');
    formatted.replace(u'-', u' ');
    bool capitalizeNext = true;
    for (auto &ch : formatted)
    {
        if (ch == u' ')
        {
            capitalizeNext = true;
        }
        else if (capitalizeNext)
        {
            ch = ch.toUpper();
            capitalizeNext = false;
        }
    }
    return formatted;
}

PolandBotRoleInfo makeRoleInfo(const QString &slug)
{
    QString displayName;
    QString description;
    for (const auto &entry : CANONICAL_ROLES)
    {
        if (entry.slug == slug)
        {
            displayName = entry.displayName.toString();
            description = entry.description.toString();
            break;
        }
    }
    if (displayName.isEmpty())
    {
        displayName = formatUnknownRoleName(slug);
        description = u"Poland_BOT role"_s;
    }

    const auto base = QString::fromLatin1(BADGES_BASE_URL);
    const auto img1x = base + u"/1x/"_s + slug + u".webp"_s;
    const auto img2x = base + u"/2x/"_s + slug + u".webp"_s;
    const auto img4x = base + u"/4x/"_s + slug + u".webp"_s;

    const auto tooltip =
        (displayName.startsWith(u"poland_bot"_s, Qt::CaseInsensitive)
             ? displayName
             : u"Poland_BOT "_s + displayName)
            .toHtmlEscaped();

    auto emote = std::make_shared<const Emote>(Emote{
        .name = EmoteName{u"polandbot:"_s + slug},
        .images =
            ImageSet{
                Image::fromUrl(Url{img1x}, 1.0, BADGE_BASE_SIZE),
                Image::fromUrl(Url{img2x}, 0.5, BADGE_BASE_SIZE * 2),
                Image::fromUrl(Url{img4x}, 0.25, BADGE_BASE_SIZE * 4),
            },
        .tooltip = Tooltip{tooltip},
        .homePage = Url{u"https://devpoland.xyz/polandbot/"_s},
        .id = EmoteId{slug},
    });

    return PolandBotRoleInfo{
        .slug = slug,
        .displayName = std::move(displayName),
        .description = std::move(description),
        .image1x = img1x,
        .image2x = img2x,
        .image4x = img4x,
        .emote = std::move(emote),
    };
}

}  // namespace

void PolandBotBadges::initialize()
{
    this->refreshTimer_.setInterval(REFRESH_INTERVAL);
    QObject::connect(&this->refreshTimer_, &QTimer::timeout, this, [this] {
        if (getSettings()->showBadgesPolandBot)
        {
            this->load();
        }
    });
    this->refreshTimer_.start();

    // Nothing is requested from devpoland.xyz while its badges are turned off
    getSettings()->showBadgesPolandBot.connect(
        [this](bool enabled, const auto &) {
            if (!enabled)
            {
                return;
            }
            if (!this->initialized_)
            {
                QTimer::singleShot(3900, this, [this] {
                    if (getSettings()->showBadgesPolandBot)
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

std::vector<EmotePtr> PolandBotBadges::getBadges(const QString &userID) const
{
    std::shared_lock lock(this->mutex_);
    const auto found = this->users_.find(userID);
    if (found == this->users_.end())
    {
        return {};
    }
    return found->second;
}

std::vector<PolandBotRoleInfo> PolandBotBadges::getAllRoles() const
{
    std::shared_lock lock(this->mutex_);
    return this->roles_;
}

QStringList PolandBotBadges::getUserRoleSlugs(const QString &userID) const
{
    std::shared_lock lock(this->mutex_);
    const auto found = this->userRoleSlugs_.find(userID);
    if (found == this->userRoleSlugs_.end())
    {
        return {};
    }
    return found->second;
}

bool PolandBotBadges::applyPayload(const QByteArray &payload)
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
    std::vector<QString> orderedSlugs;
    std::set<QString> seenSlugs;

    for (const auto &entry : CANONICAL_ROLES)
    {
        const auto slug = entry.slug.toString();
        if (root.value(slug).isArray())
        {
            orderedSlugs.push_back(slug);
            seenSlugs.insert(slug);
        }
    }

    std::vector<QString> extraSlugs;
    for (auto it = root.constBegin(); it != root.constEnd(); ++it)
    {
        const auto slug = it.key();
        if (seenSlugs.contains(slug) || !it.value().isArray() ||
            !validRoleSlug(slug))
        {
            continue;
        }
        extraSlugs.push_back(slug);
    }
    std::ranges::sort(extraSlugs);
    for (auto &slug : extraSlugs)
    {
        orderedSlugs.push_back(std::move(slug));
    }

    std::vector<PolandBotRoleInfo> roles;
    roles.reserve(orderedSlugs.size());
    std::unordered_map<QString, std::vector<EmotePtr>> users;
    std::unordered_map<QString, QStringList> userRoleSlugs;

    for (const auto &slug : orderedSlugs)
    {
        const auto ids = root.value(slug).toArray();
        auto info = makeRoleInfo(slug);
        const auto emote = info.emote;
        roles.push_back(std::move(info));

        for (const auto &val : ids)
        {
            const auto userID = val.toString().trimmed();
            if (!validUserId(userID))
            {
                continue;
            }
            auto &list = users[userID];
            if (std::ranges::find(list, emote) == list.end())
            {
                list.push_back(emote);
                userRoleSlugs[userID].push_back(slug);
            }
        }
    }

    const auto roleCount = roles.size();
    const auto userCount = users.size();
    {
        std::unique_lock lock(this->mutex_);
        this->roles_.swap(roles);
        this->users_.swap(users);
        this->userRoleSlugs_.swap(userRoleSlugs);
    }

    qCDebug(chatterinoApp) << "[Poland_BOT] Loaded" << roleCount << "roles for"
                           << userCount << "users";
    return true;
}

void PolandBotBadges::reload(const std::function<void(bool)> &onDone)
{
    {
        std::unique_lock lock(this->mutex_);
        this->etag_.clear();
    }
    this->load(onDone);
}

void PolandBotBadges::load(const std::function<void(bool)> &onDone)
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

    auto request = NetworkRequest(QUrl(QString::fromLatin1(ROLES_URL)))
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
                    << "[Poland_BOT] Ignoring an invalid roles feed.";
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

            qCWarning(chatterinoApp) << "[Poland_BOT] Roles request failed:"
                                     << result.formatError();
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
