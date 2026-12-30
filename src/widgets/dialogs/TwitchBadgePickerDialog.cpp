// SPDX-FileCopyrightText: 2025 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#include "widgets/dialogs/TwitchBadgePickerDialog.hpp"

#include "Application.hpp"
#include "common/Credentials.hpp"
#include "common/network/NetworkRequest.hpp"
#include "common/network/NetworkResult.hpp"
#include "common/QLogging.hpp"
#include "controllers/accounts/AccountController.hpp"
#include "controllers/emotes/EmoteController.hpp"
#include "messages/Emote.hpp"
#include "messages/Image.hpp"
#include "messages/ImageSet.hpp"
#include "messages/layouts/MessageLayout.hpp"
#include "messages/layouts/MessageLayoutContext.hpp"
#include "messages/MessageBuilder.hpp"
#include "providers/badgehq/BadgeHQBadges.hpp"
#include "providers/betterino/BetterinoBadges.hpp"
#include "providers/moddex/ModdexBadges.hpp"
#include "providers/cyex/CyexDeckBadges.hpp"
#include "providers/cyex/CyexTvBadges.hpp"
#include "providers/turtegbot/TurtegBotBadges.hpp"
#include "providers/thisge/ThisgeBadges.hpp"
#include "providers/wydios/WydiosBadges.hpp"
#include "providers/bluzyrino/BluzyrinoBadges.hpp"
#include "providers/bttv/BttvUsernameEffects.hpp"
#include "providers/chatlee/ChatleeBadges.hpp"
#include "providers/dankchat/DankChatBadges.hpp"
#include "providers/jilchat/JilChatBadges.hpp"
#include "providers/jiltv/Jiltv.hpp"
#include "providers/jiltv/JiltvAuth.hpp"
#include "providers/moltorino/MoltorinoAuth.hpp"
#include "providers/moltorino/MoltorinoSupporterBadges.hpp"
#include "providers/satorino/SatorinoBadges.hpp"
#include "providers/sevenoverlay/SevenOverlayBadges.hpp"
#include "providers/seventv/paints/Paint.hpp"
#include "providers/seventv/SeventvPaints.hpp"
#include "providers/solrino/SolrinoBadges.hpp"
#include "providers/twitch/api/Helix.hpp"
#include "providers/twitch/api/TwitchGql.hpp"
#include "providers/twitch/TwitchAccount.hpp"
#include "providers/twitch/TwitchBadge.hpp"
#include "providers/twitch/TwitchChannel.hpp"
#include "providers/twitch/TwitchUsers.hpp"
#include "singletons/Fonts.hpp"
#include "singletons/helper/GifTimer.hpp"
#include "singletons/Settings.hpp"
#include "singletons/Theme.hpp"
#include "singletons/WindowManager.hpp"
#include "util/Clipboard.hpp"
#include "util/Helpers.hpp"
#include "util/OwnBadgeLayout.hpp"
#include "util/Twitch.hpp"
#include "widgets/buttons/Button.hpp"
#include "widgets/buttons/SvgButton.hpp"
#include "widgets/dialogs/ColorPickerDialog.hpp"
#include "widgets/dialogs/JiltvSignInDialog.hpp"
#include "widgets/helper/AvatarFrame.hpp"
#include "widgets/helper/color/ColorButton.hpp"
#include "widgets/helper/Line.hpp"
#include "widgets/helper/MessageView.hpp"
#include "widgets/helper/ModernStyle.hpp"
#include "widgets/TooltipWidget.hpp"

#include <pajlada/signals/signalholder.hpp>
#include <QCheckBox>
#include <QColor>
#include <QCursor>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEvent>
#include <QHoverEvent>
#include <QGraphicsOpacityEffect>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHash>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLinearGradient>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QMouseEvent>
#include <QNetworkRequest>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpression>
#include <QRegularExpressionValidator>
#include <QResizeEvent>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QSet>
#include <QShowEvent>
#include <QSizeGrip>
#include <QStyledItemDelegate>
#include <QtGlobal>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <QVBoxLayout>
#include <QWindow>

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <optional>
#include <unordered_map>

namespace chatterino {

namespace {

constexpr QSize DEFAULT_DIALOG_SIZE(332, 440);
constexpr int HEADER_SEPARATOR_HEIGHT = 8;
constexpr int BADGE_GRID_SPACING = 4;
constexpr int BADGE_TILE_PADDING = 4;
constexpr QSize BADGE_ICON_SIZE(36, 36);
/// JilTV frames are larger than badges, so their details show
constexpr int FRAME_TILE_SIZE = 56;
constexpr float BADGE_IMAGE_SCALE =
    float(BADGE_ICON_SIZE.width()) / float(BADGE_ICON_SIZE.width() / 2);
QColor badgeSelectedColor()
{
    return modernstyle::enabled()
               ? modernstyle::colors(*getApp()->getThemes()).text
               : QColor("#9146ff");
}

int badgeTileRadius()
{
    return modernstyle::enabled() ? 8 : 3;
}
constexpr auto MOLTORINO_BADGES_URL = "https://api.moltorino.com/v2/badges";
constexpr auto JILCHAT_ALL_BADGES_URL = "https://api.jil.chat/v1/badges";
constexpr auto JILCHAT_USER_BADGES_URL =
    "https://api.jil.chat/v1/badges/user/%1";
constexpr auto JILCHAT_ACTIVE_BADGE_URL =
    "https://api.jil.chat/v1/badges/me/active";
/// The slug of a milestone badge is this and the months it is for.
constexpr QStringView JILCHAT_MILESTONE_PREFIX = u"milestone_";
constexpr auto BTTV_API_URL = "https://api.betterttv.net/3/";
constexpr auto BTTV_BADGE_PATH = "account/subscription/badge";
constexpr auto BTTV_CREDENTIAL_PROVIDER = "bttv";
/// Run in the browser console on betterttv.com: copies the user's own
/// BetterTTV token.
constexpr auto BTTV_TOKEN_COMMAND =
    "(()=>{copy(JSON.parse(localStorage.getItem('USER_TOKEN')));"
    "return 'BetterTTV token copied.'})()";
constexpr auto BTTV_EFFECT_PATH = "account/subscription/username_effect";
/// The account of the dank.chat site, as its own page uses it
constexpr auto DANKCHAT_ACCOUNT_URL = "https://dank.chat/api/me";
constexpr auto DANKCHAT_BADGE_URL = "https://dank.chat/api/me/badge";
constexpr auto DANKCHAT_SITE_URL = "https://dank.chat/account";
constexpr auto DANKCHAT_CREDENTIAL_PROVIDER = "dankchat";
constexpr auto SEVENTV_GQL_URL = "https://api.7tv.app/v4/gql";
/// Has the paint definitions in the format SeventvPaints reads.
constexpr auto SEVENTV_V3_GQL_URL = "https://7tv.io/v3/gql";
constexpr auto SEVENTV_PAINTS_QUERY =
    "query($list: [ObjectID!]) { cosmetics(list: $list) { paints { id name "
    "function color angle shape image_url repeat stops { at color } "
    "shadows { x_offset y_offset radius color } } } }";
constexpr int PAINT_TILE_HEIGHT = 50;
constexpr auto JILTV_INVENTORY_QUERY =
    "{ viewer { user { paint { id } badge { id } decoration { id } "
    "font { id } "
    "ownedPaints { paint { id name } } "
    "ownedBadges { badge { id name imageUrl } } "
    "ownedDecorations { decoration { id name imageUrl } } "
    "ownedFonts { font { id name } } } } }";
constexpr auto JILTV_EQUIP_PAINT_MUTATION =
    "mutation($id: ID) { equipPaint(paintId: $id) { paint { id } } }";
constexpr auto JILTV_EQUIP_BADGE_MUTATION =
    "mutation($id: ID) { equipBadge(badgeId: $id) { badge { id } } }";
constexpr auto JILTV_EQUIP_FRAME_MUTATION =
    "mutation($id: ID) { equipDecoration(decorationId: $id) "
    "{ decoration { id } } }";
constexpr auto JILTV_EQUIP_FONT_MUTATION =
    "mutation($id: ID) { equipFont(fontId: $id) { font { id } } }";
constexpr auto SEVENTV_CREDENTIAL_PROVIDER = "7tv";
/// Run in the browser console on 7tv.app: copies the user's own 7TV token.
constexpr auto SEVENTV_TOKEN_COMMAND =
    "(()=>{copy(localStorage.getItem('7tv-token'));"
    "return '7TV token copied.'})()";
constexpr auto SEVENTV_INVENTORY_QUERY = R"(query LeafyrinoVanityInventory {
  users {
    me {
      id
      connections { platform platformId platformDisplayName }
      style { activeBadgeId activePaintId }
      inventory(includeInaccessible: false) {
        badges { accessible to { badge { id name images { url width height scale } } } }
        paints { accessible to { paint { id name } } }
      }
    }
  }
})";
constexpr auto SEVENTV_SET_BADGE_MUTATION =
    R"(mutation SetActiveBadge($id: Id!, $badgeId: Id) {
  users { user(id: $id) { activeBadge(badgeId: $badgeId) { id } } }
})";
constexpr auto SEVENTV_SET_PAINT_MUTATION =
    R"(mutation SetActivePaint($id: Id!, $paintId: Id) {
  users { user(id: $id) { activePaint(paintId: $paintId) { id } } }
})";
constexpr auto MOLTORINO_PROFILE_URL = "https://api.moltorino.com/v2/badges/me";
constexpr auto SOLRINO_BADGES_URL =
    "https://solrino-badges.solrino-badge-server.workers.dev/v2/badges";
constexpr auto SOLRINO_PROFILE_URL =
    "https://solrino-badges.solrino-badge-server.workers.dev/v2/badges/me";
constexpr auto SATORINO_ORIGIN = "https://satorino.satos.cc";
constexpr auto SATORINO_ME_URL = "https://satorino.satos.cc/api/me";
constexpr auto SATORINO_BADGES_FEED_URL =
    "https://satorino.satos.cc/api/v2/badges";
constexpr auto SATORINO_SET_BADGE_URL = "https://satorino.satos.cc/api/badge";
constexpr auto SATORINO_SITE_URL = "https://satorino.satos.cc/badges";
constexpr auto SATORINO_CREDENTIAL_PROVIDER = "satorino";
constexpr auto BETTERINO_API_BASE = "https://api.betterino.com/v1";
constexpr auto BETTERINO_AUTH_TWITCH_URL =
    "https://api.betterino.com/v1/auth/twitch";
constexpr auto BETTERINO_AUTH_ME_URL = "https://api.betterino.com/v1/auth/me";
constexpr auto BETTERINO_SELECT_BADGE_URL =
    "https://api.betterino.com/v1/users/badges/select";
constexpr auto BETTERINO_SITE_URL = "https://betterino.com/badges/";
constexpr auto BETTERINO_ORIGIN = "https://betterino.com";
constexpr auto BETTERINO_PROXY_URL = "https://betterino.com/badges/proxy.php";
constexpr auto BETTERINO_CREDENTIAL_PROVIDER = "betterino";
constexpr QStringView BETTERINO_COOKIE_PREFIX = u"phpsessid:";
constexpr auto CYEX_GQL_URL = "https://api.cyex.tv/v1/gql";
constexpr auto CYEX_SITE_URL = "https://cyex.tv";
constexpr auto CYEX_ACCOUNT_SETTINGS_URL =
    "https://cyex.tv/settings/account";
constexpr auto CYEX_CREDENTIAL_PROVIDER = "cyex";
constexpr QStringView CYEX_COOKIE_PREFIX = u"cookie:";
constexpr auto TURTEG_API_BASE = "https://turteg-api.xslash.ovh/v1";
constexpr auto TURTEG_SITE_URL = "https://turteg.xslash.ovh";
constexpr auto TURTEG_CREDENTIAL_PROVIDER = "turtegbot";
constexpr auto THISGE_API_BASE = "https://api.thisge.app";
constexpr auto THISGE_SITE_URL = "https://thisge.app/customize";
constexpr auto THISGE_AUTH_ME_URL = "https://api.thisge.app/auth/me";
constexpr auto THISGE_ORIGIN = "https://thisge.app";
constexpr auto THISGE_CREDENTIAL_PROVIDER = "thisge";
constexpr auto WYDIOS_API_BASE = "https://api.wydios.de";
constexpr auto WYDIOS_ORIGIN = "https://wydios.de";
constexpr auto WYDIOS_DASHBOARD_URL = "https://wydios.de/dashboard";
constexpr auto WYDIOS_CREDENTIAL_PROVIDER = "wydios";
constexpr QStringView WYDIOS_COOKIE_PREFIX = u"cookie:";
constexpr auto MODDEX_SITE_URL = "https://moddex.tv/support";
constexpr auto MODDEX_RSC_URL = "https://moddex.tv/support?_rsc";
constexpr auto MODDEX_SESSION_URL = "https://moddex.tv/api/auth/session";
constexpr auto MODDEX_ORIGIN = "https://moddex.tv";
constexpr auto MODDEX_CREDENTIAL_PROVIDER = "moddex";
constexpr auto MODDEX_SESSION_COOKIE = "__Secure-authjs.session-token";
constexpr auto MODDEX_SELECT_ACTION_DEFAULT =
    "40a99e5274ab0af70de73d621b9dbee8a60a050f7d";
constexpr auto MODDEX_ANIMATE_ACTION_DEFAULT =
    "404c88cf7d4734ab71b5427d11badf05bde78b9a06";

int scaledSeparatorHeight(float scale)
{
    if (modernstyle::enabled())
    {
        return 0;
    }
    return std::max(1, int(HEADER_SEPARATOR_HEIGHT * scale));
}

int scaledMetric(float scale, int base, int minimum)
{
    return std::max(minimum, int(std::round(base * scale)));
}

int contentHorizontalMargin(float scale)
{
    return scaledMetric(scale, 12, 6);
}

int badgeTileSize()
{
    return BADGE_ICON_SIZE.width() + BADGE_TILE_PADDING * 2;
}

int badgeGridColumnsForWidth(int availableWidth, int tileSize = 0)
{
    if (availableWidth <= 0)
    {
        const int fallbackWidth =
            DEFAULT_DIALOG_SIZE.width() - contentHorizontalMargin(1.0F) * 2;
        availableWidth = fallbackWidth;
    }

    const int stride =
        (tileSize > 0 ? tileSize : badgeTileSize()) + BADGE_GRID_SPACING;
    return std::max(1, (availableWidth + BADGE_GRID_SPACING) / stride);
}

bool badgeMatchesSearch(const GqlBadge &badge, const QString &needle)
{
    if (needle.isEmpty())
    {
        return true;
    }

    return badge.title.contains(needle, Qt::CaseInsensitive) ||
           badge.setID.contains(needle, Qt::CaseInsensitive);
}

QLabel *makeEmptyListLabel(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setObjectName("TwitchBadgePickerEmpty");
    label->setWordWrap(true);
    label->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    return label;
}

ImageSet badgeImages(const GqlBadge &badge)
{
    const auto base = BADGE_ICON_SIZE / 2;

    ImagePtr image1;
    ImagePtr image2;
    ImagePtr image3;

    if (!badge.image1x.isEmpty())
    {
        image1 = Image::fromUrl(Url{badge.image1x}, 2, base);
    }
    if (!badge.image2x.isEmpty())
    {
        image2 = Image::fromUrl(Url{badge.image2x}, 1, BADGE_ICON_SIZE);
    }
    if (!badge.image4x.isEmpty())
    {
        image3 = Image::fromUrl(Url{badge.image4x}, 0.5, BADGE_ICON_SIZE * 2);
    }

    // Fall back to the best available resolution when a slot is missing.
    if (!image2 && image1)
    {
        image2 = image1;
    }
    if (!image3 && image2)
    {
        image3 = image2;
    }
    if (!image1 && image2)
    {
        image1 = image2;
    }
    if (!image2 && image3)
    {
        image2 = image3;
    }
    if (!image1 && image3)
    {
        image1 = image3;
    }

    const auto empty = getEmptyImagePtr();
    return ImageSet{
        image1 ? image1 : empty,
        image2 ? image2 : empty,
        image3 ? image3 : empty,
    };
}

/// `round` draws a circle instead of a rounded square, e.g. for frames
void paintBadgeTileBackground(QPainter &painter, const QRect &rect,
                              bool underMouse, bool isDown, bool round = false)
{
    const auto *theme = getApp()->getThemes();
    auto bg = theme->splits.header.background;
    auto border = theme->splits.header.border;

    if (underMouse)
    {
        bg = theme->isLightTheme() ? bg.darker(105) : bg.lighter(115);
        border = theme->splits.header.focusedBorder;
    }
    if (isDown)
    {
        bg = theme->isLightTheme() ? bg.darker(112) : bg.lighter(125);
    }

    if (modernstyle::enabled())
    {
        const auto colors = modernstyle::colors(*theme);
        bg = isDown       ? colors.thumb
             : underMouse ? colors.surfaceHover
                          : colors.surface;
        border = bg;
    }

    painter.setPen(QPen(border, 1));
    painter.setBrush(bg);
    if (round)
    {
        painter.drawEllipse(rect);
    }
    else
    {
        painter.drawRoundedRect(rect, badgeTileRadius(), badgeTileRadius());
    }
}

void paintBadgeTileFocusRing(QPainter &painter, const QRect &rect,
                             bool round = false)
{
    auto focus = getApp()->getThemes()->window.text;
    focus.setAlpha(200);
    painter.setPen(QPen(focus, 1));
    painter.setBrush(Qt::NoBrush);
    if (round)
    {
        painter.drawEllipse(rect.adjusted(1, 1, -1, -1));
    }
    else
    {
        painter.drawRoundedRect(rect.adjusted(1, 1, -1, -1), badgeTileRadius(),
                                badgeTileRadius());
    }
}

class BadgePickerToggleSwitch final : public QPushButton
{
public:
    BadgePickerToggleSwitch(QWidget *parent)
        : QPushButton(parent)
    {
        this->setObjectName("TwitchBadgePickerToggleSwitch");
        this->setCheckable(true);
        this->setFlat(true);
        this->setCursor(Qt::PointingHandCursor);
        this->setFocusPolicy(Qt::StrongFocus);
        this->setAttribute(Qt::WA_Hover, true);
        this->updateMetrics(1.0F);
    }

    void updateMetrics(float scale)
    {
        this->setFixedSize(scaledMetric(scale, 38, 28),
                           scaledMetric(scale, 20, 14));
        this->update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);

        const auto *theme = getApp()->getThemes();
        const auto track = this->rect().adjusted(0, 0, -1, -1);
        const int knobMargin = 2;
        const int knobDiameter = track.height() - knobMargin * 2;

        auto trackBg = theme->splits.input.background;
        auto trackBorder = theme->splits.header.border;

        if (this->isChecked())
        {
            trackBg = badgeSelectedColor();
            trackBorder = trackBg;
        }
        else if (this->underMouse() && this->isEnabled())
        {
            trackBg = theme->isLightTheme() ? trackBg.darker(104)
                                            : trackBg.lighter(108);
            trackBorder = theme->splits.header.focusedBorder;
        }

        if (!this->isEnabled())
        {
            trackBg.setAlpha(120);
            trackBorder.setAlpha(120);
        }

        const qreal radius = track.height() / 2.0;
        painter.setPen(QPen(trackBorder, 1));
        painter.setBrush(trackBg);
        painter.drawRoundedRect(track, radius, radius);

        const int knobX = this->isChecked()
                              ? track.right() - knobMargin - knobDiameter + 1
                              : track.left() + knobMargin;
        const QRectF knobRect(knobX, track.top() + knobMargin, knobDiameter,
                              knobDiameter);

        auto knobColor = QColor("#ffffff");
        if (modernstyle::enabled() && this->isChecked())
        {
            knobColor = modernstyle::colors(*theme).base;
        }
        if (!this->isEnabled())
        {
            knobColor.setAlpha(180);
        }

        painter.setPen(Qt::NoPen);
        painter.setBrush(knobColor);
        painter.drawEllipse(knobRect);

        if (this->hasFocus())
        {
            paintBadgeTileFocusRing(painter, track);
        }
    }
};

QWidget *makeSettingRow(const QString &labelText,
                        BadgePickerToggleSwitch *toggle, QWidget *parent,
                        float scale)
{
    auto *row = new QWidget(parent);
    row->setObjectName("TwitchBadgePickerSettingRow");

    auto *rowLayout = new QHBoxLayout(row);
    rowLayout->setContentsMargins(
        scaledMetric(scale, 8, 4), scaledMetric(scale, 6, 3),
        scaledMetric(scale, 8, 4), scaledMetric(scale, 6, 3));
    rowLayout->setSpacing(scaledMetric(scale, 8, 4));

    auto *label = new QLabel(labelText, row);
    label->setObjectName("TwitchBadgePickerSettingLabel");
    label->setWordWrap(true);
    label->setFont(getApp()->getFonts()->getFont(FontStyle::UiMedium, scale));

    rowLayout->addWidget(label, 1);
    rowLayout->addWidget(toggle, 0, Qt::AlignRight | Qt::AlignVCenter);

    return row;
}

/// The months a JilChat milestone badge is for; -1 for the other badges.
int jilChatMilestoneMonths(QStringView slug)
{
    if (!slug.startsWith(JILCHAT_MILESTONE_PREFIX))
    {
        return -1;
    }
    return slug.mid(JILCHAT_MILESTONE_PREFIX.size()).toInt();
}

/// The tooltip of the tile under the mouse. The pickers share it; it goes
/// away with the picker it was made for and is made again when needed.
QPointer<TooltipWidget> &tileTooltip()
{
    static QPointer<TooltipWidget> tooltip;
    return tooltip;
}

void showTileTooltip(QWidget *tile)
{
    const auto text = tile->toolTip();
    auto *window = dynamic_cast<BaseWidget *>(tile->window());
    if (text.isEmpty() || window == nullptr)
    {
        return;
    }
    auto &tooltip = tileTooltip();
    if (tooltip.isNull())
    {
        tooltip = new TooltipWidget(window);
    }
    tooltip->setOne(TooltipEntry{
        .image = nullptr,
        .text = text,
    });

    // Centered below the tile, wherever the mouse entered it; above the tile
    // if the screen ends below.
    const auto place = [&] {
        constexpr int gap = 4;
        const auto below =
            tile->mapToGlobal(QPoint(tile->width() / 2, tile->height()));
        int y = below.y() + gap;
        if (const auto *screen = QGuiApplication::screenAt(below);
            screen != nullptr &&
            y + tooltip->height() > screen->availableGeometry().bottom())
        {
            y = tile->mapToGlobal(QPoint(0, 0)).y() - gap - tooltip->height();
        }
        tooltip->moveTo({below.x() - (tooltip->width() / 2), y},
                        widgets::BoundsChecking::DesiredPosition);
    };
    place();
    tooltip->show();
    // Showing it can still change its size.
    place();
}

/// Shows a tile's tooltip as soon as the mouse is on it and hides it when
/// the mouse leaves, like the badges in the chat do. Qt's own tooltips come
/// and go with a delay. Returns whether the event is dealt with.
bool handleTileTooltip(QWidget *tile, QEvent *event)
{
    switch (event->type())
    {
        case QEvent::Enter:
            showTileTooltip(tile);
            return false;
        case QEvent::Leave:
        case QEvent::Hide:
            if (auto &tooltip = tileTooltip(); !tooltip.isNull())
            {
                tooltip->hide();
            }
            return false;
        case QEvent::ToolTip:
            // Qt would show its own tooltip now. Ours is there already,
            // unless the tile never heard of the mouse entering it.
            if (tileTooltip().isNull() || !tileTooltip()->isVisible())
            {
                showTileTooltip(tile);
            }
            return true;
        default:
            return false;
    }
}

class NoBadgeTileButton final : public QPushButton
{
public:
    /// `round` for a round tile, next to the round frames
    NoBadgeTileButton(QWidget *parent, bool round = false)
        : QPushButton(parent)
        , round_(round)
    {
        this->setCursor(Qt::PointingHandCursor);
        this->setFocusPolicy(Qt::StrongFocus);
        this->setAttribute(Qt::WA_Hover, true);
        this->setFlat(true);
        if (round)
        {
            this->setFixedSize(FRAME_TILE_SIZE, FRAME_TILE_SIZE);
        }
        else
        {
            this->setFixedSize(
                BADGE_ICON_SIZE.width() + BADGE_TILE_PADDING * 2,
                BADGE_ICON_SIZE.height() + BADGE_TILE_PADDING * 2);
        }
        this->setToolTip("No Badge");
    }

    void setSelected(bool selected)
    {
        this->selected_ = selected;
        this->update();
    }

protected:
    bool event(QEvent *event) override
    {
        return handleTileTooltip(this, event) || QPushButton::event(event);
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);

        const auto rect = this->rect().adjusted(0, 0, -1, -1);

        if (this->selected_)
        {
            const auto selectionRect = this->rect().adjusted(1, 1, -2, -2);
            painter.setPen(QPen(badgeSelectedColor(), 2));
            painter.setBrush(Qt::NoBrush);
            if (this->round_)
            {
                painter.drawEllipse(selectionRect);
            }
            else
            {
                painter.drawRoundedRect(selectionRect, badgeTileRadius(),
                                        badgeTileRadius());
            }
            const auto innerRect = selectionRect.adjusted(2, 2, -2, -2);
            paintBadgeTileBackground(painter, innerRect, this->underMouse(),
                                     this->isDown(), this->round_);
        }
        else
        {
            paintBadgeTileBackground(painter, rect, this->underMouse(),
                                     this->isDown(), this->round_);
        }

        const int pad = BADGE_TILE_PADDING;
        const QRect iconRect(pad, pad, rect.width() - pad * 2,
                             rect.height() - pad * 2);
        // The middle of the background and the selection ring, which leave
        // out the last pixel; QRect::center() would round down
        const auto center = QRectF(rect).center();
        const int radius =
            std::min(iconRect.width(), iconRect.height()) / 2 - 3;

        auto iconColor = getApp()->getThemes()->window.text;
        iconColor.setAlpha(220);
        painter.setPen(QPen(iconColor, 2));
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(center, radius, radius);

        const qreal diagonal = radius * 0.70710678118;
        painter.drawLine(QPointF(center.x() - diagonal, center.y() - diagonal),
                         QPointF(center.x() + diagonal, center.y() + diagonal));

        if (this->hasFocus())
        {
            paintBadgeTileFocusRing(painter, rect, this->round_);
        }
    }

private:
    bool round_ = false;
    bool selected_ = false;
};

class BadgeTileButton final : public QPushButton
{
public:
    BadgeTileButton(const GqlBadge &badge, QWidget *parent)
        : QPushButton(parent)
        , badge_(badge)
        , images_(badgeImages(badge))
    {
        this->setCursor(Qt::PointingHandCursor);
        this->setFocusPolicy(Qt::StrongFocus);
        this->setAttribute(Qt::WA_Hover, true);
        this->setFlat(true);
        this->setFixedSize(BADGE_ICON_SIZE.width() + BADGE_TILE_PADDING * 2,
                           BADGE_ICON_SIZE.height() + BADGE_TILE_PADDING * 2);
        this->setToolTip(badge.title);

        this->connections_.managedConnect(
            getApp()->getWindows()->layoutRequested, [this](Channel *) {
                this->refreshImageIfNeeded();
            });
        // Animated badges only move when the tile is painted again.
        this->connections_.managedConnect(
            getApp()->getEmotes()->getGIFTimer()->signal, [this] {
                const auto &image =
                    this->images_.getImageOrLoaded(BADGE_IMAGE_SCALE);
                if (image->animated() && this->isVisible())
                {
                    this->update();
                }
            });
    }

    const GqlBadge &badge() const
    {
        return this->badge_;
    }

    void setSelected(bool selected)
    {
        this->selected_ = selected;
        this->update();
    }

protected:
    bool event(QEvent *event) override
    {
        return handleTileTooltip(this, event) || QPushButton::event(event);
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

        const auto rect = this->rect().adjusted(0, 0, -1, -1);

        if (this->selected_)
        {
            const auto selectionRect = this->rect().adjusted(1, 1, -2, -2);
            painter.setPen(QPen(badgeSelectedColor(), 2));
            painter.setBrush(Qt::NoBrush);
            painter.drawRoundedRect(selectionRect, badgeTileRadius(),
                                    badgeTileRadius());
            const auto innerRect = selectionRect.adjusted(2, 2, -2, -2);
            paintBadgeTileBackground(painter, innerRect, this->underMouse(),
                                     this->isDown());
        }
        else
        {
            paintBadgeTileBackground(painter, rect, this->underMouse(),
                                     this->isDown());
        }

        const int pad = BADGE_TILE_PADDING;
        const QRect imgRect(pad, pad, rect.width() - pad * 2,
                            rect.height() - pad * 2);

        const auto &image = this->images_.getImageOrLoaded(BADGE_IMAGE_SCALE);
        if (auto pixmap = image->pixmapOrLoad())
        {
            this->attemptRefresh_ = false;
            painter.drawPixmap(imgRect, *pixmap, pixmap->rect());
        }
        else
        {
            this->attemptRefresh_ = true;
            auto muted = getApp()->getThemes()->window.text;
            muted.setAlpha(50);
            painter.setBrush(muted);
            painter.setPen(Qt::NoPen);
            painter.drawRoundedRect(imgRect, 2, 2);
        }

        if (this->hasFocus())
        {
            paintBadgeTileFocusRing(painter, rect);
        }
    }

private:
    void refreshImageIfNeeded()
    {
        if (!this->attemptRefresh_)
        {
            return;
        }

        const auto &image = this->images_.getImageOrLoaded(BADGE_IMAGE_SCALE);
        if (image->pixmapOrLoad())
        {
            this->attemptRefresh_ = false;
            this->update();
        }
    }

    GqlBadge badge_;
    ImageSet images_;
    bool selected_ = false;
    bool attemptRefresh_ = false;
    pajlada::Signals::SignalHolder connections_;
};

/// The user's name in a 7TV paint with the paint's name below, like in
/// Moltorino.
class PaintTileButton final : public QPushButton
{
public:
    /// `jiltv` for a JilTV paint, else a 7TV one.
    PaintTileButton(QString paintId, QString paintName, QString userName,
                    const QColor &userColor, QWidget *parent,
                    bool jiltv = false,
                    std::shared_ptr<Paint> customPaint = {})
        : QPushButton(parent)
        , jiltv_(jiltv)
        , customPaint_(std::move(customPaint))
        , paintId_(std::move(paintId))
        , paintName_(std::move(paintName))
        , userName_(std::move(userName))
        , userColor_(userColor)
    {
        this->setCursor(Qt::PointingHandCursor);
        this->setAttribute(Qt::WA_Hover, true);
        this->setFlat(true);
        this->setFixedHeight(PAINT_TILE_HEIGHT);
        this->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

        // Animated paints only move when the tile is painted again.
        this->connections_.managedConnect(
            getApp()->getEmotes()->getGIFTimer()->signal, [this] {
                const auto paint = this->paint();
                if (paint && paint->animated() && this->isVisible())
                {
                    this->update();
                }
            });
    }

    void setSelected(bool selected)
    {
        this->selected_ = selected;
        this->update();
    }

protected:
    void paintEvent(QPaintEvent * /*event*/) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

        const auto rect = this->rect().adjusted(0, 0, -1, -1);
        if (this->selected_)
        {
            const auto selectionRect = this->rect().adjusted(1, 1, -2, -2);
            painter.setPen(QPen(badgeSelectedColor(), 2));
            painter.setBrush(Qt::NoBrush);
            painter.drawRoundedRect(selectionRect, badgeTileRadius(),
                                    badgeTileRadius());
            paintBadgeTileBackground(painter,
                                     selectionRect.adjusted(2, 2, -2, -2),
                                     this->underMouse(), this->isDown());
        }
        else
        {
            paintBadgeTileBackground(painter, rect, this->underMouse(),
                                     this->isDown());
        }

        // The name, in the paint if there is one.
        auto nameFont = this->font();
        nameFont.setBold(true);
        nameFont.setPointSizeF(nameFont.pointSizeF() * 1.15);
        const QFontMetricsF nameMetrics(nameFont);
        const auto nameText = nameMetrics.elidedText(
            this->userName_, Qt::ElideRight, rect.width() - 8);
        const QSizeF nameSize(nameMetrics.horizontalAdvance(nameText) + 2,
                              nameMetrics.height());
        const QPointF namePos((rect.width() - nameSize.width()) / 2, 5);

        const auto paint = this->paint();
        if (paint)
        {
            const auto pixmap =
                paint->getPixmap(nameText, nameFont, this->userColor_, nameSize,
                                 1.0F, float(this->devicePixelRatioF()));
            painter.drawPixmap(namePos, pixmap);
        }
        else
        {
            painter.setFont(nameFont);
            painter.setPen(this->userColor_);
            painter.drawText(QRectF(namePos, nameSize), Qt::AlignLeft,
                             nameText);
        }

        // The paint's name below.
        auto label = getApp()->getThemes()->window.text;
        label.setAlpha(180);
        painter.setFont(this->font());
        painter.setPen(label);
        const QRectF labelRect(
            4, rect.height() - QFontMetricsF(this->font()).height() - 5,
            rect.width() - 8, QFontMetricsF(this->font()).height());
        painter.drawText(labelRect, Qt::AlignHCenter,
                         QFontMetricsF(this->font())
                             .elidedText(this->paintName_, Qt::ElideRight,
                                         labelRect.width()));

        if (this->hasFocus())
        {
            paintBadgeTileFocusRing(painter, rect);
        }
    }

private:
    std::shared_ptr<Paint> paint() const
    {
        if (this->customPaint_)
        {
            return this->customPaint_;
        }
        if (this->paintId_.isEmpty())
        {
            return nullptr;
        }
        return this->jiltv_
                   ? Jiltv::instance().paintById(this->paintId_)
                   : getApp()->getSeventvPaints()->getPaintById(this->paintId_);
    }

    bool jiltv_ = false;
    std::shared_ptr<Paint> customPaint_;
    QString paintId_;
    QString paintName_;
    QString userName_;
    QColor userColor_;
    bool selected_ = false;
    pajlada::Signals::SignalHolder connections_;
};

/// The user's name in a JilTV name font (and the JilTV paint worn now) with
/// the font's name below.
class FontTileButton final : public QPushButton
{
public:
    /// An empty `fontId` shows the default font.
    FontTileButton(QString fontId, QString fontName, QString paintId,
                   QString userName, const QColor &userColor, QWidget *parent)
        : QPushButton(parent)
        , fontId_(std::move(fontId))
        , fontName_(std::move(fontName))
        , paintId_(std::move(paintId))
        , userName_(std::move(userName))
        , userColor_(userColor)
    {
        this->setCursor(Qt::PointingHandCursor);
        this->setAttribute(Qt::WA_Hover, true);
        this->setFlat(true);
        this->setFixedHeight(PAINT_TILE_HEIGHT);
        this->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

        // Paint again while the font file loads, and for animated paints.
        this->connections_.managedConnect(
            getApp()->getEmotes()->getGIFTimer()->signal, [this] {
                if (!this->isVisible())
                {
                    return;
                }
                const auto paint = this->paint();
                if ((!this->fontId_.isEmpty() && !this->fontLoaded_) ||
                    (paint && paint->animated()))
                {
                    this->update();
                }
            });
    }

    void setSelected(bool selected)
    {
        this->selected_ = selected;
        this->update();
    }

protected:
    void paintEvent(QPaintEvent * /*event*/) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

        const auto rect = this->rect().adjusted(0, 0, -1, -1);
        if (this->selected_)
        {
            const auto selectionRect = this->rect().adjusted(1, 1, -2, -2);
            painter.setPen(QPen(badgeSelectedColor(), 2));
            painter.setBrush(Qt::NoBrush);
            painter.drawRoundedRect(selectionRect, badgeTileRadius(),
                                    badgeTileRadius());
            paintBadgeTileBackground(painter,
                                     selectionRect.adjusted(2, 2, -2, -2),
                                     this->underMouse(), this->isDown());
        }
        else
        {
            paintBadgeTileBackground(painter, rect, this->underMouse(),
                                     this->isDown());
        }

        // The name in the font; the default font until its file is there.
        auto baseFont = this->font();
        baseFont.setBold(true);
        baseFont.setPointSizeF(baseFont.pointSizeF() * 1.15);
        auto nameFont = baseFont;
        qreal shift = 0;
        if (!this->fontId_.isEmpty())
        {
            const auto font =
                Jiltv::instance().fontById(this->fontId_, baseFont);
            this->fontLoaded_ = font.has_value();
            if (font)
            {
                nameFont = font->font;
                shift = font->shift;
            }
        }
        const QFontMetricsF nameMetrics(nameFont);
        const auto nameText = nameMetrics.elidedText(
            this->userName_, Qt::ElideRight, rect.width() - 8);
        const QSizeF nameSize(nameMetrics.horizontalAdvance(nameText) + 2,
                              nameMetrics.height());
        const QPointF namePos((rect.width() - nameSize.width()) / 2, 5 + shift);

        const auto paint = this->paint();
        if (paint)
        {
            const auto pixmap =
                paint->getPixmap(nameText, nameFont, this->userColor_, nameSize,
                                 1.0F, float(this->devicePixelRatioF()));
            painter.drawPixmap(namePos, pixmap);
        }
        else
        {
            painter.setFont(nameFont);
            painter.setPen(this->userColor_);
            painter.drawText(QRectF(namePos, nameSize), Qt::AlignLeft,
                             nameText);
        }

        // The font's name below.
        auto label = getApp()->getThemes()->window.text;
        label.setAlpha(180);
        painter.setFont(this->font());
        painter.setPen(label);
        const QRectF labelRect(
            4, rect.height() - QFontMetricsF(this->font()).height() - 5,
            rect.width() - 8, QFontMetricsF(this->font()).height());
        painter.drawText(labelRect, Qt::AlignHCenter,
                         QFontMetricsF(this->font())
                             .elidedText(this->fontName_, Qt::ElideRight,
                                         labelRect.width()));

        if (this->hasFocus())
        {
            paintBadgeTileFocusRing(painter, rect);
        }
    }

private:
    std::shared_ptr<Paint> paint() const
    {
        if (this->paintId_.isEmpty())
        {
            return nullptr;
        }
        return Jiltv::instance().paintById(this->paintId_);
    }

    QString fontId_;
    QString fontName_;
    QString paintId_;
    QString userName_;
    QColor userColor_;
    bool selected_ = false;
    bool fontLoaded_ = false;
    pajlada::Signals::SignalHolder connections_;
};

/// Draws a profile picture with a frame around it; the picture and frame
/// come from functions, asked whenever it is painted.
class AvatarWithFrame : public QWidget
{
public:
    AvatarWithFrame(std::function<ImagePtr()> avatar,
                    std::function<ImagePtr()> frame, QWidget *parent)
        : QWidget(parent)
        , avatar_(std::move(avatar))
        , frame_(std::move(frame))
    {
        this->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        // Repaint while images load, and for animated frames
        this->connections_.managedConnect(
            getApp()->getEmotes()->getGIFTimer()->signal, [this] {
                if (this->isVisible() && this->needsRepaint())
                {
                    this->update();
                }
            });
        this->connections_.managedConnect(
            getApp()->getWindows()->layoutRequested, [this](Channel *) {
                if (this->isVisible() && this->needsRepaint())
                {
                    this->update();
                }
            });
    }

    void paintInto(QPainter &painter, const QRectF &rect)
    {
        const auto avatar = this->avatar_ ? this->avatar_() : nullptr;
        const auto frame = this->frame_ ? this->frame_() : nullptr;
        QPixmap avatarPixmap;
        bool loading = false;
        if (avatar)
        {
            if (auto pixmap = avatar->pixmapOrLoad())
            {
                avatarPixmap = *pixmap;
            }
            else
            {
                loading = true;
            }
        }
        if (!paintAvatarWithFrame(painter, rect, avatarPixmap, frame))
        {
            loading = true;
        }
        this->loading_ = loading;
        this->animated_ = frame && frame->animated();
    }

protected:
    void paintEvent(QPaintEvent * /*event*/) override
    {
        QPainter painter(this);
        const auto side = std::min(this->width(), this->height());
        this->paintInto(painter,
                        QRectF((this->width() - side) / 2.0,
                               (this->height() - side) / 2.0, side, side));
    }

private:
    bool needsRepaint() const
    {
        return this->loading_ || this->animated_;
    }

    std::function<ImagePtr()> avatar_;
    std::function<ImagePtr()> frame_;
    bool loading_ = true;
    bool animated_ = false;
    pajlada::Signals::SignalHolder connections_;
};

/// A JilTV frame around the own profile picture, to pick it.
class FrameTileButton final : public QPushButton
{
public:
    FrameTileButton(const GqlBadge &frame, std::function<ImagePtr()> avatar,
                    const ImagePtr &frameImage, QWidget *parent)
        : QPushButton(parent)
    {
        this->setCursor(Qt::PointingHandCursor);
        this->setFocusPolicy(Qt::StrongFocus);
        this->setAttribute(Qt::WA_Hover, true);
        this->setFlat(true);
        this->setFixedSize(FRAME_TILE_SIZE, FRAME_TILE_SIZE);
        this->setToolTip(frame.title);
        this->picture_ = new AvatarWithFrame(
            std::move(avatar),
            [frameImage] {
                return frameImage;
            },
            this);
        this->picture_->hide();
        // The hidden picture doesn't repaint itself, so the tile does
        this->connections_.managedConnect(
            getApp()->getEmotes()->getGIFTimer()->signal, [this] {
                if (this->isVisible())
                {
                    this->update();
                }
            });
    }

    void setSelected(bool selected)
    {
        this->selected_ = selected;
        this->update();
    }

protected:
    bool event(QEvent *event) override
    {
        return handleTileTooltip(this, event) || QPushButton::event(event);
    }

    void paintEvent(QPaintEvent * /*event*/) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        const auto rect = this->rect().adjusted(0, 0, -1, -1);
        if (this->selected_)
        {
            const auto selectionRect = this->rect().adjusted(1, 1, -2, -2);
            painter.setPen(QPen(badgeSelectedColor(), 2));
            painter.setBrush(Qt::NoBrush);
            painter.drawEllipse(selectionRect);
            paintBadgeTileBackground(painter,
                                     selectionRect.adjusted(2, 2, -2, -2),
                                     this->underMouse(), this->isDown(), true);
        }
        else
        {
            paintBadgeTileBackground(painter, rect, this->underMouse(),
                                     this->isDown(), true);
        }

        // A gap to the round edge, like badges have to theirs
        const int pad = BADGE_TILE_PADDING;
        const auto side = std::min(rect.width(), rect.height()) - (pad * 2);
        this->picture_->paintInto(
            painter, QRectF((rect.width() - side) / 2.0,
                            (rect.height() - side) / 2.0, side, side));

        if (this->hasFocus())
        {
            paintBadgeTileFocusRing(painter, rect, true);
        }
    }

private:
    AvatarWithFrame *picture_{};
    bool selected_ = false;
    pajlada::Signals::SignalHolder connections_;
};

/// The user's name with a BetterTTV username effect and the effect's name
/// below, like the 7TV paints.
class BttvEffectTileButton final : public QPushButton
{
public:
    /// `effect` is null for no effect.
    BttvEffectTileButton(const BttvUsernameEffect *effect, QString userName,
                         const QColor &userColor, QWidget *parent)
        : QPushButton(parent)
        , effectId_(effect == nullptr ? QString{} : effect->id)
        , label_(effect == nullptr ? QStringLiteral("No effect")
                                   : effect->label)
        , userName_(std::move(userName))
        , userColor_(userColor)
    {
        this->setCursor(Qt::PointingHandCursor);
        this->setAttribute(Qt::WA_Hover, true);
        this->setFlat(true);
        this->setFixedHeight(PAINT_TILE_HEIGHT);
        this->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

        if (effect != nullptr && !effect->texture.isEmpty())
        {
            this->texture_ = Image::fromUrl(Url{effect->texture});
            this->outline_ = QColor(effect->outline);
        }

        // The effects move; the texture also has to be loaded first.
        this->connections_.managedConnect(
            getApp()->getEmotes()->getGIFTimer()->signal, [this] {
                if (!this->isVisible())
                {
                    return;
                }
                if (this->texture_ != nullptr)
                {
                    // The texture moves by a fraction of a pixel per frame;
                    // a new picture every half pixel looks the same.
                    const auto step = int(textureOffset() * 2);
                    if (step != this->paintedStep_)
                    {
                        this->update();
                    }
                }
                else if (this->effectId_ == u"flare")
                {
                    // The light is only there half of the time.
                    const bool lit = flarePhase() < 1.0;
                    if (lit || this->flareLit_)
                    {
                        this->flareLit_ = lit;
                        this->update();
                    }
                }
            });
    }

    void setSelected(bool selected)
    {
        this->selected_ = selected;
        this->update();
    }

    /// Draws the tile dimmed. An opacity effect on the widget would do the
    /// same, but draws every frame of the moving name twice.
    void setLocked(bool locked)
    {
        this->locked_ = locked;
        this->update();
    }

protected:
    bool event(QEvent *event) override
    {
        return handleTileTooltip(this, event) || QPushButton::event(event);
    }

    void paintEvent(QPaintEvent * /*event*/) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        if (this->locked_)
        {
            painter.setOpacity(0.35);
        }

        const auto rect = this->rect().adjusted(0, 0, -1, -1);
        if (this->selected_)
        {
            const auto selectionRect = this->rect().adjusted(1, 1, -2, -2);
            painter.setPen(QPen(badgeSelectedColor(), 2));
            painter.setBrush(Qt::NoBrush);
            painter.drawRoundedRect(selectionRect, badgeTileRadius(),
                                    badgeTileRadius());
            paintBadgeTileBackground(painter,
                                     selectionRect.adjusted(2, 2, -2, -2),
                                     this->underMouse(), this->isDown());
        }
        else
        {
            paintBadgeTileBackground(painter, rect, this->underMouse(),
                                     this->isDown());
        }

        auto nameFont = this->font();
        nameFont.setBold(true);
        nameFont.setPointSizeF(nameFont.pointSizeF() * 1.15);
        const QFontMetricsF nameMetrics(nameFont);
        const auto nameText = nameMetrics.elidedText(
            this->userName_, Qt::ElideRight, rect.width() - 12);
        const auto nameWidth = nameMetrics.horizontalAdvance(nameText);
        const QPointF namePos((rect.width() - nameWidth) / 2, 5);
        QPainterPath name;
        name.addText(namePos.x(), namePos.y() + nameMetrics.ascent(), nameFont,
                     nameText);

        painter.setPen(Qt::NoPen);
        if (this->texture_ != nullptr)
        {
            // An outline that is thicker below, then the moving texture.
            painter.setPen(QPen(this->outline_, 2, Qt::SolidLine, Qt::RoundCap,
                                Qt::RoundJoin));
            painter.setBrush(this->outline_);
            painter.drawPath(name.translated(0, 2));
            painter.drawPath(name);
            painter.setPen(Qt::NoPen);

            const auto pixmap = this->texture_->pixmapOrLoad();
            if (pixmap)
            {
                this->paintedStep_ = int(textureOffset() * 2);
                const auto offset = this->paintedStep_ / 2.0;
                QBrush brush(*pixmap);
                brush.setTransform(QTransform::fromTranslate(-offset, -offset));
                painter.setBrush(brush);
            }
            else
            {
                painter.setBrush(this->userColor_);
            }
            painter.drawPath(name);
        }
        else if (this->effectId_ == u"glow")
        {
            // A soft light around the name in its color.
            auto light = this->userColor_;
            light.setAlpha(22);
            painter.setBrush(Qt::NoBrush);
            for (const int width : {12, 9, 6, 3})
            {
                painter.setPen(QPen(light, width, Qt::SolidLine, Qt::RoundCap,
                                    Qt::RoundJoin));
                painter.drawPath(name);
            }
            painter.setPen(Qt::NoPen);
            painter.setBrush(this->userColor_);
            painter.drawPath(name);
        }
        else
        {
            painter.setBrush(this->userColor_);
            painter.drawPath(name);
            if (this->effectId_ == u"flare")
            {
                // A light that crosses the name in the first half of every
                // eight seconds.
                const auto phase = flarePhase();
                if (phase < 1.0)
                {
                    const auto center =
                        namePos.x() - nameWidth + (4 * nameWidth * phase);
                    const auto reach = 0.2 * nameWidth;
                    QColor shine((this->userColor_.red() + (4 * 255)) / 5,
                                 (this->userColor_.green() + (4 * 255)) / 5,
                                 (this->userColor_.blue() + (4 * 255)) / 5);
                    auto clear = shine;
                    clear.setAlpha(0);
                    QLinearGradient gradient(center - reach, 0, center + reach,
                                             0);
                    gradient.setColorAt(0, clear);
                    gradient.setColorAt(0.5, shine);
                    gradient.setColorAt(1, clear);
                    painter.setBrush(gradient);
                    painter.drawPath(name);
                }
            }
        }

        // The effect's name below.
        auto label = getApp()->getThemes()->window.text;
        label.setAlpha(180);
        painter.setFont(this->font());
        painter.setPen(label);
        const QRectF labelRect(
            4, rect.height() - QFontMetricsF(this->font()).height() - 5,
            rect.width() - 8, QFontMetricsF(this->font()).height());
        painter.drawText(
            labelRect, Qt::AlignHCenter,
            QFontMetricsF(this->font())
                .elidedText(this->label_, Qt::ElideRight, labelRect.width()));

        if (this->hasFocus())
        {
            paintBadgeTileFocusRing(painter, rect);
        }
    }

private:
    /// Below 1 while the light of the flare crosses the name: the first
    /// half of every eight seconds.
    static double flarePhase()
    {
        return double(QDateTime::currentMSecsSinceEpoch() % 8000) / 4000.0;
    }

    /// How far the 96 pixel texture has moved; once around in 16 seconds.
    static double textureOffset()
    {
        return double(QDateTime::currentMSecsSinceEpoch() % 16000) * 96.0 /
               16000.0;
    }

    QString effectId_;
    QString label_;
    QString userName_;
    QColor userColor_;
    ImagePtr texture_;
    QColor outline_;
    /// The texture's position at the last paint, in half pixels.
    int paintedStep_ = -1;
    bool flareLit_ = false;
    bool locked_ = false;
    bool selected_ = false;
    pajlada::Signals::SignalHolder connections_;
};

constexpr int ORDER_KEY_ROLE = Qt::UserRole;
constexpr int ORDER_VISIBLE_ROLE = Qt::UserRole + 1;

/// Where the eye of a row of the badge order is
QRect orderEyeRect(QRect row, qreal scale)
{
    const int width = qRound(34 * scale);
    return {row.right() - width, row.top(), width, row.height()};
}

/// A row of the badge order: a grip, the name of the badge and an eye that
/// shows and hides it. Taken from Moltorino.
class BadgeOrderDelegate final : public QStyledItemDelegate
{
public:
    explicit BadgeOrderDelegate(QObject *parent = nullptr)
        : QStyledItemDelegate(parent)
    {
    }

    std::function<void(const QString &, bool)> visibilityChanged;
    float uiScale = 1.F;

    QSize sizeHint(const QStyleOptionViewItem &option,
                   const QModelIndex & /*index*/) const override
    {
        // No width of its own: the row is as wide as the list
        return QSize{0, std::max(qRound(32 * this->uiScale),
                                 option.fontMetrics.height() + 8)};
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override
    {
        painter->save();
        const bool selected = option.state.testFlag(QStyle::State_Selected);
        const bool hovered = option.state.testFlag(QStyle::State_MouseOver);
        auto background = getTheme()->splits.input.background;
        if (selected)
        {
            background = getTheme()->tabs.selected.backgrounds.regular;
        }
        else if (hovered)
        {
            background = getTheme()->splits.header.background;
        }
        painter->fillRect(option.rect, background);

        auto text =
            selected ? getTheme()->tabs.selected.text : getTheme()->window.text;
        auto muted = text;
        muted.setAlpha(155);

        painter->setPen(Qt::NoPen);
        painter->setBrush(muted);
        const int gripX = option.rect.left() + qRound(10 * this->uiScale);
        const int centerY = option.rect.center().y();
        for (int xOffset : {0, 5})
        {
            for (int yOffset : {-5, 0, 5})
            {
                painter->drawEllipse(QPoint{gripX + xOffset, centerY + yOffset},
                                     1, 1);
            }
        }

        painter->setPen(text);
        painter->setFont(option.font);
        const QRect textRect = option.rect.adjusted(
            qRound(30 * this->uiScale), 0, -qRound(42 * this->uiScale), 0);
        painter->drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft,
                          index.data(Qt::DisplayRole).toString());

        const bool visible = index.data(ORDER_VISIBLE_ROLE).toBool();
        const auto eyeRect =
            orderEyeRect(option.rect, this->uiScale)
                .adjusted(qRound(7 * this->uiScale), qRound(8 * this->uiScale),
                          -qRound(7 * this->uiScale),
                          -qRound(8 * this->uiScale));
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setPen(QPen(visible ? text : muted, 1.5));
        QPainterPath eye;
        eye.moveTo(eyeRect.left(), eyeRect.center().y());
        eye.cubicTo(eyeRect.left() + 5, eyeRect.top(), eyeRect.right() - 5,
                    eyeRect.top(), eyeRect.right(), eyeRect.center().y());
        eye.cubicTo(eyeRect.right() - 5, eyeRect.bottom(), eyeRect.left() + 5,
                    eyeRect.bottom(), eyeRect.left(), eyeRect.center().y());
        painter->drawPath(eye);
        if (visible)
        {
            painter->setBrush(text);
            painter->drawEllipse(eyeRect.center(), 2, 2);
        }
        else
        {
            painter->drawLine(eyeRect.topLeft(), eyeRect.bottomRight());
        }
        painter->restore();
    }

    bool editorEvent(QEvent *event, QAbstractItemModel *model,
                     const QStyleOptionViewItem &option,
                     const QModelIndex &index) override
    {
        if (event->type() != QEvent::MouseButtonRelease)
        {
            return false;
        }
        const auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() != Qt::LeftButton ||
            !orderEyeRect(option.rect, this->uiScale).contains(mouse->pos()))
        {
            return false;
        }
        const bool visible = index.data(ORDER_VISIBLE_ROLE).toBool();
        const auto key = index.data(ORDER_KEY_ROLE).toString();
        const bool changed =
            model->setData(index, !visible, ORDER_VISIBLE_ROLE);
        if (changed)
        {
            model->setData(index,
                           visible ? QStringLiteral("Hidden in chat")
                                   : QStringLiteral("Visible in chat"),
                           Qt::ToolTipRole);
            if (this->visibilityChanged)
            {
                this->visibilityChanged(key, !visible);
            }
        }
        return changed;
    }
};

/// A field for saturation and value with a bar for the hue beneath.
/// Taken from Moltorino.
class InlineColorPicker final : public QWidget
{
public:
    explicit InlineColorPicker(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        this->setObjectName(QStringLiteral("InlineColorPicker"));
        this->setMinimumHeight(108);
        this->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

        this->setMouseTracking(true);
        this->setCursor(Qt::CrossCursor);
        this->setColor(QColor(QStringLiteral("#FF7F50")));
    }

    void setColor(const QColor &color)
    {
        if (!color.isValid())
        {
            return;
        }
        const auto hue = color.hsvHueF();
        if (hue >= 0.0F)
        {
            this->hue_ = hue;
        }
        this->saturation_ = color.hsvSaturationF();
        this->value_ = color.valueF();
        this->update();
    }

    /// Whether the color is being changed with the mouse right now
    bool dragging() const
    {
        return this->dragging_;
    }

    /// Called while the color is changed with the mouse
    std::function<void(const QColor &)> colorChanged;

protected:
    void paintEvent(QPaintEvent * /*event*/) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const auto field = this->fieldRect();
        const auto hueBar = this->hueRect();

        QLinearGradient saturation(field.topLeft(), field.topRight());
        saturation.setColorAt(0.0, Qt::white);
        saturation.setColorAt(
            1.0, QColor::fromHsvF(static_cast<float>(this->hue_), 1.0F, 1.0F));
        painter.fillRect(field, saturation);
        QLinearGradient value(field.topLeft(), field.bottomLeft());
        value.setColorAt(0.0, QColor(0, 0, 0, 0));
        value.setColorAt(1.0, Qt::black);
        painter.fillRect(field, value);

        QLinearGradient hues(hueBar.topLeft(), hueBar.topRight());
        for (int i = 0; i <= 6; ++i)
        {
            hues.setColorAt(
                i / 6.0,
                QColor::fromHsvF(static_cast<float>(i) / 6.0F, 1.0F, 1.0F));
        }
        painter.fillRect(hueBar, hues);

        auto border = getTheme()->splits.header.border;
        painter.setPen(border);
        painter.drawRect(field.adjusted(0, 0, -1, -1));
        painter.drawRect(hueBar.adjusted(0, 0, -1, -1));

        const QPointF fieldPoint{
            field.left() + (this->saturation_ * (field.width() - 1)),
            field.top() + ((1.0 - this->value_) * (field.height() - 1))};
        painter.setPen(QPen(Qt::black, 3));
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(fieldPoint, 5, 5);
        painter.setPen(QPen(Qt::white, 1));
        painter.drawEllipse(fieldPoint, 5, 5);

        const auto hueX = hueBar.left() + (this->hue_ * (hueBar.width() - 1));
        painter.setPen(QPen(Qt::black, 3));
        painter.drawLine(QPointF{hueX, qreal(hueBar.top() - 1)},
                         QPointF{hueX, qreal(hueBar.bottom() + 1)});
        painter.setPen(QPen(Qt::white, 1));
        painter.drawLine(QPointF{hueX, qreal(hueBar.top() - 1)},
                         QPointF{hueX, qreal(hueBar.bottom() + 1)});
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() != Qt::LeftButton)
        {
            return;
        }
        const auto point = event->position().toPoint();
        const bool huePressed =
            this->hueRect().adjusted(0, -4, 0, 4).contains(point);
        if (!huePressed && !this->fieldRect().contains(point))
        {
            this->dragging_ = false;
            event->accept();
            return;
        }
        this->dragging_ = true;
        this->draggingHue_ = huePressed;
        this->updateFromPoint(point);
        event->accept();
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (this->dragging_ && event->buttons().testFlag(Qt::LeftButton))
        {
            this->updateFromPoint(event->position().toPoint());
            event->accept();
        }
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton)
        {
            this->dragging_ = false;
            this->draggingHue_ = false;
            event->accept();
        }
    }

private:
    QRect fieldRect() const
    {
        return QRect{0, 0, this->width(), this->height() - 25};
    }

    QRect hueRect() const
    {
        return QRect{0, this->height() - 17, this->width(), 13};
    }

    void updateFromPoint(QPoint point)
    {
        if (this->draggingHue_)
        {
            const auto rect = this->hueRect();
            this->hue_ = std::clamp((point.x() - rect.left()) /
                                        double(std::max(1, rect.width() - 1)),
                                    0.0, 1.0);
        }
        else
        {
            const auto rect = this->fieldRect();
            this->saturation_ =
                std::clamp((point.x() - rect.left()) /
                               double(std::max(1, rect.width() - 1)),
                           0.0, 1.0);
            this->value_ =
                1.0 - std::clamp((point.y() - rect.top()) /
                                     double(std::max(1, rect.height() - 1)),
                                 0.0, 1.0);
        }
        const auto color =
            QColor::fromHsvF(static_cast<float>(this->hue_),
                             static_cast<float>(this->saturation_),
                             static_cast<float>(this->value_));
        this->update();
        if (this->colorChanged)
        {
            this->colorChanged(color);
        }
    }

    double hue_ = 0.0;
    double saturation_ = 1.0;
    double value_ = 1.0;
    bool dragging_ = false;
    bool draggingHue_ = false;
};

class ColorTileButton final : public QPushButton
{
public:
    ColorTileButton(const QColor &color, const QString &label, QWidget *parent)
        : QPushButton(parent)
        , color_(color)
        , label_(label)
    {
        this->setCursor(Qt::PointingHandCursor);
        this->setFocusPolicy(Qt::StrongFocus);
        this->setAttribute(Qt::WA_Hover, true);
        this->setFlat(true);
        this->setFixedSize(BADGE_ICON_SIZE.width() + BADGE_TILE_PADDING * 2,
                           BADGE_ICON_SIZE.height() + BADGE_TILE_PADDING * 2);
        this->setToolTip(label);
    }

    void setSelected(bool selected)
    {
        this->selected_ = selected;
        this->update();
    }

protected:
    bool event(QEvent *event) override
    {
        return handleTileTooltip(this, event) || QPushButton::event(event);
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);

        const auto rect = this->rect().adjusted(0, 0, -1, -1);

        if (this->selected_)
        {
            const auto selectionRect = this->rect().adjusted(1, 1, -2, -2);
            painter.setPen(QPen(badgeSelectedColor(), 2));
            painter.setBrush(Qt::NoBrush);
            painter.drawRoundedRect(selectionRect, badgeTileRadius(),
                                    badgeTileRadius());
            const auto innerRect = selectionRect.adjusted(2, 2, -2, -2);
            paintBadgeTileBackground(painter, innerRect, this->underMouse(),
                                     this->isDown());
        }
        else
        {
            paintBadgeTileBackground(painter, rect, this->underMouse(),
                                     this->isDown());
        }

        const int pad = BADGE_TILE_PADDING;
        const QRect colorRect(pad, pad, rect.width() - pad * 2,
                              rect.height() - pad * 2);

        painter.setPen(QPen(getApp()->getThemes()->splits.header.border, 1));
        painter.setBrush(this->color_);
        painter.drawRoundedRect(colorRect, 2, 2);

        if (this->hasFocus())
        {
            paintBadgeTileFocusRing(painter, rect);
        }
    }

private:
    QColor color_;
    QString label_;
    bool selected_ = false;
};

bool isValidCustomHexColor(const QString &text)
{
    static const QRegularExpression re(QStringLiteral("^#[0-9A-Fa-f]{6}$"));
    return re.match(text.trimmed()).hasMatch();
}

QString normalizeCustomHexInput(const QString &text)
{
    const auto trimmed = text.trimmed();
    if (trimmed.isEmpty() || trimmed.startsWith('#'))
    {
        return trimmed;
    }

    static const QRegularExpression hexOnly(
        QStringLiteral("^[0-9A-Fa-f]{1,6}$"));
    if (hexOnly.match(trimmed).hasMatch())
    {
        return '#' + trimmed;
    }

    return trimmed;
}

std::vector<BadgePreviewFallback> toBadgePreviewFallbacks(
    const std::unordered_map<QString, GqlBadge> &lookup)
{
    std::vector<BadgePreviewFallback> result;
    result.reserve(lookup.size());

    for (const auto &[setID, badge] : lookup)
    {
        std::ignore = setID;
        result.push_back({
            .setID = badge.setID,
            .version = badge.version,
            .title = badge.title,
            .image1x = badge.image1x,
            .image2x = badge.image2x,
            .image4x = badge.image4x,
        });
    }

    return result;
}

const GqlBadge *findAuthorityBadge(const QVector<GqlBadge> &badges,
                                   const QString &setID)
{
    for (const auto &badge : badges)
    {
        if (badge.setID.compare(setID, Qt::CaseInsensitive) == 0)
        {
            return &badge;
        }
    }

    return nullptr;
}

bool isLeadModeratorSet(const QString &setID)
{
    return setID.compare(QStringLiteral("lead_moderator"),
                         Qt::CaseInsensitive) == 0;
}

bool hasLeadModeratorChoice(const GqlChatSettingsBadges &badgeState)
{
    return findAuthorityBadge(badgeState.authorityBadges,
                              QStringLiteral("lead_moderator")) != nullptr &&
           findAuthorityBadge(badgeState.authorityBadges,
                              QStringLiteral("moderator")) != nullptr;
}

bool usesLeadModeratorBadge(const GqlChatSettingsBadges &badgeState)
{
    if (!badgeState.selectedAuthorityBadge.setID.isEmpty())
    {
        return isLeadModeratorSet(badgeState.selectedAuthorityBadge.setID);
    }

    // Twitch defaults lead mods to the hammer badge.
    return findAuthorityBadge(badgeState.authorityBadges,
                              QStringLiteral("lead_moderator")) != nullptr;
}

std::vector<TwitchBadge> collectPreviewBadges(
    const GqlChatSettingsBadges &badgeState, TwitchChannel *channel,
    const QString &userId)
{
    std::vector<TwitchBadge> badges;
    QSet<QString> addedSetIds;

    const auto addBadge = [&](const QString &setID, const QString &version) {
        if (setID.isEmpty() || addedSetIds.contains(setID))
        {
            return;
        }
        addedSetIds.insert(setID);
        badges.emplace_back(setID, version);
    };

    if (!badgeState.selectedAuthorityBadge.setID.isEmpty())
    {
        addBadge(badgeState.selectedAuthorityBadge.setID,
                 badgeState.selectedAuthorityBadge.version);
    }
    else
    {
        const auto *leadBadge = findAuthorityBadge(
            badgeState.authorityBadges, QStringLiteral("lead_moderator"));
        if (leadBadge != nullptr)
        {
            addBadge(leadBadge->setID, leadBadge->version);
        }
        else
        {
            for (const auto &badge : badgeState.authorityBadges)
            {
                addBadge(badge.setID, badge.version);
            }
        }
    }

    if (channel != nullptr)
    {
        const auto snapshot = channel->getMessageSnapshot(100);
        for (auto it = snapshot.rbegin(); it != snapshot.rend(); ++it)
        {
            if ((*it)->userID != userId)
            {
                continue;
            }

            for (const auto &tb : (*it)->twitchBadges)
            {
                if (tb.flag_ == MessageElementFlag::BadgeSubscription)
                {
                    addBadge(tb.key_, tb.value_);
                }
            }
            break;
        }
    }

    // Custom channel badges replace the global vanity badge, not the sub badge.
    if (badgeState.useCustomChannelBadge)
    {
        addBadge(badgeState.selectedChannelBadge.setID,
                 badgeState.selectedChannelBadge.version);
    }
    else
    {
        addBadge(badgeState.selectedGlobalBadge.setID,
                 badgeState.selectedGlobalBadge.version);
    }

    return badges;
}

std::unordered_map<QString, GqlBadge> gqlBadgeLookup(
    const GqlChatSettingsBadges &badgeState)
{
    std::unordered_map<QString, GqlBadge> lookup;

    const auto add = [&](const GqlBadge &badge) {
        if (!badge.setID.isEmpty())
        {
            lookup[badge.setID] = badge;
        }
    };

    for (const auto &badge : badgeState.authorityBadges)
    {
        add(badge);
    }
    add(badgeState.selectedAuthorityBadge);
    add(badgeState.selectedGlobalBadge);
    add(badgeState.selectedChannelBadge);

    for (const auto &badge : badgeState.availableGlobal)
    {
        add(badge);
    }
    for (const auto &badge : badgeState.availableChannel)
    {
        add(badge);
    }

    return lookup;
}

QString resolveSelfDisplayName(const QString &userId, const QString &loginName,
                               TwitchChannel *channel)
{
    if (auto twitchUser = getApp()->getTwitchUsers()->resolveID({userId});
        twitchUser && !twitchUser->displayName.isEmpty())
    {
        return twitchUser->displayName;
    }

    if (channel != nullptr)
    {
        const auto snapshot = channel->getMessageSnapshot(100);
        for (auto it = snapshot.rbegin(); it != snapshot.rend(); ++it)
        {
            if ((*it)->userID != userId)
            {
                continue;
            }

            if (!(*it)->displayName.isEmpty())
            {
                return (*it)->displayName;
            }

            if (!(*it)->localizedName.isEmpty())
            {
                return (*it)->localizedName;
            }
            break;
        }
    }

    return loginName;
}

int contentHorizontalChrome(float scale)
{
    return contentHorizontalMargin(scale) * 2 + scaledMetric(scale, 12, 8);
}

int measureMessageContentWidth(const MessagePtr &message, float scale,
                               float dpr)
{
    if (message == nullptr)
    {
        return 0;
    }

    MessageLayout layout(message);
    MessageColors colors;
    colors.applyTheme(getApp()->getThemes(), false, 255);

    constexpr int PROBE_WIDTH = 10000;
    layout.layout(
        {
            .messageColors = colors,
            .flags = getApp()->getWindows()->getWordFlags(),
            .width = PROBE_WIDTH,
            .scale = scale,
            .imageScale = scale * dpr,
            .selectedChannel = nullptr,
            .message = *message,
        },
        false);

    return layout.getLayoutContentWidth();
}

}  // namespace

std::vector<QPointer<TwitchBadgePickerDialog>>
    TwitchBadgePickerDialog::activeDialogs_;

TwitchBadgePickerDialog::TwitchBadgePickerDialog(TwitchChannel *channel,
                                                 QWidget *parent)
    : DraggablePopup(true, parent)
    , channel_(channel)
{
    this->setAttribute(Qt::WA_DeleteOnClose);
    this->setObjectName("TwitchBadgePickerDialog");
    this->setWindowTitle("Select Badge");
    this->setScaleIndependentSize(DEFAULT_DIALOG_SIZE);

    auto *container = this->getLayoutContainer();
    container->setObjectName("TwitchBadgePickerDialogRoot");
    container->setMouseTracking(true);
    this->mainLayout_ = new QVBoxLayout(container);
    this->mainLayout_->setSpacing(0);

    // Header
    this->headerWidget_ = new QWidget(container);
    this->headerWidget_->setObjectName("TwitchBadgePickerHeader");
    auto *headerLayout = new QHBoxLayout(this->headerWidget_);
    headerLayout->setContentsMargins(0, 0, 0, 0);
    headerLayout->setSpacing(4);

    this->headerTitleLabel_ = new QLabel("Select Badge", this->headerWidget_);
    this->headerTitleLabel_->setObjectName("TwitchBadgePickerTitle");
    headerLayout->addWidget(this->headerTitleLabel_);
    headerLayout->addStretch(1);

    this->pinButton_ = this->createPinButton();
    headerLayout->addWidget(this->pinButton_);

    this->closeButton_ = new SvgButton(
        {.dark = ":/buttons/cancel.svg", .light = ":/buttons/cancelDark.svg"},
        this, QSize{3, 3});
    this->closeButton_->setScaleIndependentSize(18, 18);
    this->closeButton_->setToolTip("Close");
    this->closeButton_->setCursor(Qt::PointingHandCursor);
    this->closeButton_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    QObject::connect(this->closeButton_, &Button::leftClicked, this,
                     &QWidget::close);
    headerLayout->addWidget(this->closeButton_);
    this->mainLayout_->addWidget(this->headerWidget_);

    auto *separator = new Line(false);
    separator->setObjectName("TwitchBadgePickerDialogSeparator");
    separator->setFixedHeight(scaledSeparatorHeight(this->scale()));
    this->mainLayout_->addWidget(separator);

    this->previewWidget_ = new QWidget(container);
    this->previewWidget_->setObjectName("TwitchBadgePickerPreview");
    auto *previewLayout = new QVBoxLayout(this->previewWidget_);
    previewLayout->setContentsMargins(0, scaledMetric(this->scale(), 4, 2), 0,
                                      scaledMetric(this->scale(), 4, 2));
    previewLayout->setSpacing(0);
    auto *previewRow = new QHBoxLayout();
    previewRow->setContentsMargins(0, 0, 0, 0);
    previewRow->setSpacing(scaledMetric(this->scale(), 6, 3));
    this->previewAvatar_ = new AvatarWithFrame(
        [this] {
            return this->ownAvatar_;
        },
        [this] {
            return this->previewFrame();
        },
        this->previewWidget_);
    const int avatarSide = scaledMetric(this->scale(), 40, 24);
    this->previewAvatar_->setFixedSize(avatarSide, avatarSide);
    previewRow->addWidget(this->previewAvatar_, 0, Qt::AlignVCenter);
    this->previewView_ = new MessageView(this->previewWidget_);
    previewRow->addWidget(this->previewView_, 1);
    previewLayout->addLayout(previewRow);
    this->loadOwnAvatar();
    this->mainLayout_->addWidget(this->previewWidget_);

    // Tab rows
    const int tabSpacing = 4;
    const int tabTopMargin = scaledMetric(this->scale(), 4, 2);
    auto *tabRows = new QVBoxLayout();
    tabRows->setSpacing(tabSpacing);
    tabRows->setContentsMargins(0, tabTopMargin, 0, 0);

    auto *badgeTabRow = new QHBoxLayout();
    badgeTabRow->setSpacing(tabSpacing);

    this->globalTabButton_ = new QPushButton("Global Badge", container);
    this->globalTabButton_->setObjectName("TwitchBadgePickerTab");
    this->globalTabButton_->setCheckable(true);
    this->globalTabButton_->setChecked(true);
    this->globalTabButton_->setCursor(Qt::PointingHandCursor);
    this->globalTabButton_->setSizePolicy(QSizePolicy::Expanding,
                                          QSizePolicy::Fixed);
    QObject::connect(this->globalTabButton_, &QPushButton::clicked, this,
                     [this] {
                         this->switchView(View::GlobalBadges);
                     });

    this->channelTabButton_ = new QPushButton("Channel Badge", container);
    this->channelTabButton_->setObjectName("TwitchBadgePickerTab");
    this->channelTabButton_->setCheckable(true);
    this->channelTabButton_->setChecked(false);
    this->channelTabButton_->setCursor(Qt::PointingHandCursor);
    this->channelTabButton_->setSizePolicy(QSizePolicy::Expanding,
                                           QSizePolicy::Fixed);
    QObject::connect(this->channelTabButton_, &QPushButton::clicked, this,
                     [this] {
                         this->switchView(View::ChannelBadges);
                     });

    badgeTabRow->addWidget(this->globalTabButton_, 1);
    badgeTabRow->addWidget(this->channelTabButton_, 1);
    tabRows->addLayout(badgeTabRow);

    auto *otherTabRow = new QHBoxLayout();
    otherTabRow->setSpacing(tabSpacing);

    this->colorTabButton_ = new QPushButton("Color", container);
    this->colorTabButton_->setObjectName("TwitchBadgePickerTab");
    this->colorTabButton_->setCheckable(true);
    this->colorTabButton_->setChecked(false);
    this->colorTabButton_->setCursor(Qt::PointingHandCursor);
    this->colorTabButton_->setSizePolicy(QSizePolicy::Expanding,
                                         QSizePolicy::Fixed);
    QObject::connect(this->colorTabButton_, &QPushButton::clicked, this,
                     [this] {
                         this->switchView(View::Color);
                     });

    this->eventTabButton_ = new QPushButton("Missing / Soon", container);
    this->eventTabButton_->setObjectName("TwitchBadgePickerTab");
    this->eventTabButton_->setCheckable(true);
    this->eventTabButton_->setChecked(false);
    this->eventTabButton_->setCursor(Qt::PointingHandCursor);
    this->eventTabButton_->setSizePolicy(QSizePolicy::Expanding,
                                         QSizePolicy::Fixed);
    QObject::connect(this->eventTabButton_, &QPushButton::clicked, this,
                     [this] {
                         this->switchView(View::EventBadges);
                     });

    this->moltorinoTabButton_ = new QPushButton("Moltorino", container);
    this->moltorinoTabButton_->setObjectName("TwitchBadgePickerTab");
    this->moltorinoTabButton_->setCheckable(true);
    this->moltorinoTabButton_->setChecked(false);
    this->moltorinoTabButton_->setCursor(Qt::PointingHandCursor);
    this->moltorinoTabButton_->setSizePolicy(QSizePolicy::Expanding,
                                             QSizePolicy::Fixed);
    QObject::connect(this->moltorinoTabButton_, &QPushButton::clicked, this,
                     [this] {
                         this->switchView(View::Moltorino);
                     });

    // Roughly in the order the badges have in the chat, each paint before
    // the badge of the same service; the rest comes last.
    tabRows->addLayout(otherTabRow);

    auto *extraTabRow = new QHBoxLayout();
    extraTabRow->setSpacing(tabSpacing);
    const auto makeTab = [&](QHBoxLayout *tabRow, const QString &text,
                             View view) {
        auto *button = new QPushButton(text, container);
        button->setObjectName("TwitchBadgePickerTab");
        button->setCheckable(true);
        button->setCursor(Qt::PointingHandCursor);
        button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        QObject::connect(button, &QPushButton::clicked, this, [this, view] {
            this->switchView(view);
        });
        tabRow->addWidget(button, 1);
        return button;
    };
    this->bttvEffectTabButton_ =
        makeTab(otherTabRow, "BTTV Paint", View::BttvEffects);
    this->bttvTabButton_ = makeTab(otherTabRow, "BTTV Badge", View::Bttv);
    otherTabRow->addWidget(this->moltorinoTabButton_, 1);
    this->solrinoTabButton_ = makeTab(otherTabRow, "Solrino", View::Solrino);
    this->satorinoTabButton_ = makeTab(otherTabRow, "Satorino", View::Satorino);
    this->chatleeTabButton_ = makeTab(otherTabRow, "Chatlee", View::Chatlee);
    auto *paintTabRow = new QHBoxLayout();
    paintTabRow->setSpacing(tabSpacing);
    this->bluzyrinoTabButton_ =
        makeTab(paintTabRow, "Bluzyrino", View::Bluzyrino);
    this->jilChatTabButton_ = makeTab(paintTabRow, "JilChat", View::JilChat);
    this->dankChatTabButton_ = makeTab(paintTabRow, "DankChat", View::DankChat);
    this->badgeHQTabButton_ = makeTab(paintTabRow, "BadgeHQ", View::BadgeHQ);
    this->sevenOverlayTabButton_ =
        makeTab(paintTabRow, "7Overlay", View::SevenOverlay);
    this->sevenTvPaintTabButton_ =
        makeTab(paintTabRow, "7TV Paint", View::SevenTvPaints);
    tabRows->addLayout(paintTabRow);
    auto *jiltvTabRow = new QHBoxLayout();
    jiltvTabRow->setSpacing(tabSpacing);
    this->jiltvPaintTabButton_ =
        makeTab(jiltvTabRow, "JilTV Paint", View::JiltvPaints);
    this->jiltvBadgeTabButton_ =
        makeTab(jiltvTabRow, "JilTV Badge", View::JiltvBadges);
    this->jiltvFrameTabButton_ =
        makeTab(jiltvTabRow, "JilTV Frame", View::JiltvFrames);
    this->jiltvFontTabButton_ =
        makeTab(jiltvTabRow, "JilTV Font", View::JiltvFonts);
    // Right after the Twitch badges
    tabRows->insertLayout(1, jiltvTabRow);
    auto *customTabRow = new QHBoxLayout();
    customTabRow->setSpacing(tabSpacing);
    this->moddexTabButton_ = makeTab(customTabRow, "Moddex", View::Moddex);
    this->betterinoTabButton_ =
        makeTab(customTabRow, "Betterino", View::Betterino);
    this->cyexTvTabButton_ = makeTab(customTabRow, "Cyex TV", View::CyexTv);
    this->cyexPaintTabButton_ =
        makeTab(customTabRow, "Cyex Paint", View::CyexPaint);
    tabRows->addLayout(customTabRow);
    auto *customTabRow2 = new QHBoxLayout();
    customTabRow2->setSpacing(tabSpacing);
    this->cyexDeckTabButton_ =
        makeTab(customTabRow2, "Cyex Deck", View::CyexDeck);
    this->turtegBotTabButton_ =
        makeTab(customTabRow2, "TurtegBot", View::TurtegBot);
    this->thisgeTabButton_ = makeTab(customTabRow2, "Thisge", View::Thisge);
    this->wydiosTabButton_ = makeTab(customTabRow2, "Wydios", View::Wydios);
    tabRows->addLayout(customTabRow2);
    this->sevenTvBadgeTabButton_ =
        makeTab(extraTabRow, "7TV Badge", View::SevenTvBadges);
    extraTabRow->addWidget(this->colorTabButton_, 1);
    extraTabRow->addWidget(this->eventTabButton_, 1);
    this->orderTabButton_ = makeTab(extraTabRow, "Order", View::Order);
    tabRows->addLayout(extraTabRow);
    this->mainLayout_->addLayout(tabRows);
    this->tabRows_ = tabRows;

    this->searchInput_ = new QLineEdit(container);
    this->searchInput_->setObjectName("TwitchBadgePickerSearch");
    this->searchInput_->setPlaceholderText("Search...");
    this->searchInput_->setClearButtonEnabled(true);
    QObject::connect(this->searchInput_, &QLineEdit::textChanged, this,
                     [this](const QString &text) {
                         this->searchQuery_ = text;
                         this->rebuildContent();
                         if (this->searchInput_ != nullptr)
                         {
                             this->searchInput_->setFocus(Qt::OtherFocusReason);
                             this->searchInput_->setCursorPosition(
                                 this->searchQuery_.size());
                         }
                     });
    this->searchRowWidget_ = new QWidget(container);
    auto *searchRow = new QHBoxLayout(this->searchRowWidget_);
    searchRow->setContentsMargins(0, scaledMetric(this->scale(), 4, 2), 0,
                                  scaledMetric(this->scale(), 4, 2));
    searchRow->addWidget(this->searchInput_);
    this->mainLayout_->addWidget(this->searchRowWidget_);

    // Scroll area
    this->scrollArea_ = new QScrollArea(container);
    this->scrollArea_->setObjectName("TwitchBadgePickerScrollArea");
    this->scrollArea_->setFrameShape(QFrame::NoFrame);
    this->scrollArea_->setWidgetResizable(true);
    this->scrollArea_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    this->scrollArea_->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    this->scrollArea_->viewport()->setAutoFillBackground(false);
    this->mainLayout_->addWidget(this->scrollArea_, 1);

    this->contentWidget_ = new QWidget();
    this->contentWidget_->setObjectName("TwitchBadgePickerDialogContent");
    this->contentWidget_->setMinimumWidth(0);
    this->contentWidget_->setSizePolicy(QSizePolicy::Ignored,
                                        QSizePolicy::Preferred);
    this->contentLayout_ = new QVBoxLayout(this->contentWidget_);
    this->contentLayout_->setContentsMargins(
        0, scaledMetric(this->scale(), 7, 4), 0,
        scaledMetric(this->scale(), 8, 4));
    this->contentLayout_->setSpacing(scaledMetric(this->scale(), 7, 4));
    this->scrollArea_->setWidget(this->contentWidget_);

    // The preview shows the badges of other providers too; they change when
    // one is picked here.
    this->signalHolder_.managedConnect(
        getApp()->getWindows()->badgesUpdated, [this](const QString &) {
            // The Bluzyrino tab shows what
            // the registry lists.
            if (this->view_ == View::Bluzyrino && !this->actionInFlight_)
            {
                this->rebuildContent();
                return;
            }
            this->updatePreview();
        });

    this->signalHolder_.managedConnect(
        BttvUsernameEffects::instance().effectsUpdated, [this] {
            if (this->view_ == View::BttvEffects && !this->actionInFlight_)
            {
                this->rebuildContent();
            }
        });

    this->setAttribute(Qt::WA_Hover, true);
    this->setMouseTracking(true);
    this->installEventFilter(this);
    container->installEventFilter(this);
    this->headerWidget_->installEventFilter(this);
    this->scrollArea_->installEventFilter(this);
    this->scrollArea_->viewport()->installEventFilter(this);

    this->sizeGrip_ = new QSizeGrip(this);
    this->sizeGrip_->setObjectName("TwitchBadgePickerSizeGrip");
    this->sizeGrip_->setCursor(Qt::SizeFDiagCursor);
    this->sizeGrip_->setToolTip(QStringLiteral("Drag to resize"));
    const int gripSize = scaledMetric(this->scale(), 14, 12);
    this->sizeGrip_->setFixedSize(gripSize, gripSize);
    this->sizeGrip_->installEventFilter(this);
    this->sizeGrip_->move(this->width() - gripSize, this->height() - gripSize);
    this->sizeGrip_->raise();

    this->refreshStyle();
    this->rebuildContent();
}

void TwitchBadgePickerDialog::showDialog(TwitchChannel *channel,
                                         QWidget *parent)
{
    if (!channel)
        return;

    for (auto it = activeDialogs_.begin(); it != activeDialogs_.end();)
    {
        if (it->isNull())
        {
            it = activeDialogs_.erase(it);
            continue;
        }
        if ((*it)->channel_ == channel)
        {
            (*it)->raise();
            (*it)->activateWindow();
            (*it)->loadBadges(true);
            return;
        }
        ++it;
    }

    auto *dialog = new TwitchBadgePickerDialog(channel, parent);
    activeDialogs_.push_back(dialog);

    dialog->applySizeConstraints();
    const int savedW = getSettings()->badgePickerWidth.getValue();
    const int savedH = getSettings()->badgePickerHeight.getValue();
    if (savedW > 0 && savedH > 0)
    {
        int targetW = std::max(dialog->minimumWidth(), savedW);
        int targetH = std::max(dialog->minimumHeight(), savedH);
        if (const auto *screen = QGuiApplication::primaryScreen())
        {
            const auto avail = screen->availableGeometry();
            targetW = std::min(targetW, avail.width() * 9 / 10);
            targetH = std::min(targetH, avail.height() * 9 / 10);
        }
        dialog->restoringSize_ = true;
        dialog->userResized_ = true;
        dialog->resize(targetW, targetH);
        dialog->restoringSize_ = false;
    }

    QPoint center = QCursor::pos();
    if (parent && parent->window())
        center = parent->window()->geometry().center();

    dialog->show();
    const auto size = dialog->size();
    dialog->showAndMoveTo(center - QPoint(size.width() / 2, size.height() / 2),
                          widgets::BoundsChecking::DesiredPosition);
    dialog->raise();
    dialog->activateWindow();
    dialog->loadBadges(false);
}

void TwitchBadgePickerDialog::themeChangedEvent()
{
    DraggablePopup::themeChangedEvent();
    this->refreshStyle();
}

void TwitchBadgePickerDialog::scaleChangedEvent(float scale)
{
    DraggablePopup::scaleChangedEvent(scale);
    this->refreshStyle();
    this->applySizeConstraints();
    this->updatePreview();
    if (this->badgeGridColumns() != this->lastBadgeGridColumns_)
    {
        this->rebuildContent();
    }
}

int TwitchBadgePickerDialog::badgeGridColumns(int tileSize) const
{
    int availableWidth = 0;
    if (this->scrollArea_ != nullptr)
    {
        availableWidth = this->scrollArea_->viewport()->width();
    }

    if (availableWidth <= 0)
    {
        const float scale = this->scale();
        availableWidth =
            int(std::round(float(this->scaleIndependentWidth()) * scale)) -
            contentHorizontalMargin(scale) * 2;
    }

    return badgeGridColumnsForWidth(availableWidth, tileSize);
}

void TwitchBadgePickerDialog::resizeEvent(QResizeEvent *event)
{
    DraggablePopup::resizeEvent(event);

    const int minW = this->minimumWidth();
    const int minH = this->minimumHeight();
    if (this->width() < minW || this->height() < minH)
    {
        this->resize(std::max(this->width(), minW),
                     std::max(this->height(), minH));
    }

    if (this->sizeGrip_ != nullptr)
    {
        this->sizeGrip_->move(this->width() - this->sizeGrip_->width(),
                              this->height() - this->sizeGrip_->height());
        this->sizeGrip_->raise();
    }

    if (this->isVisible() && !this->restoringSize_ && this->userResized_)
    {
        getSettings()->badgePickerWidth = this->width();
        getSettings()->badgePickerHeight = this->height();
    }

    if (this->badgeGridColumns() != this->lastBadgeGridColumns_)
    {
        this->rebuildContent();
    }

    if (this->scrollArea_ != nullptr)
    {
        this->scrollArea_->horizontalScrollBar()->setValue(0);
    }
}

Qt::Edges TwitchBadgePickerDialog::resizeEdgesAt(const QPoint &pos) const
{
    const int border = std::max(6, int(7 * this->scale()));
    const int cornerExtra = 4;
    Qt::Edges edges{};

    if (pos.x() <= border)
    {
        edges |= Qt::LeftEdge;
    }
    else if (pos.x() >= this->width() - border)
    {
        edges |= Qt::RightEdge;
    }

    if (pos.y() <= border)
    {
        edges |= Qt::TopEdge;
    }
    else if (pos.y() >= this->height() - border)
    {
        edges |= Qt::BottomEdge;
    }

    // Slightly larger grab zone in the bottom-right corner where the size grip
    // sits.
    if (pos.x() >= this->width() - (border + cornerExtra) &&
        pos.y() >= this->height() - (border + cornerExtra))
    {
        edges |= Qt::RightEdge | Qt::BottomEdge;
    }

    return edges;
}

void TwitchBadgePickerDialog::updateResizeCursor(Qt::Edges edges)
{
    auto *container = this->getLayoutContainer();
    if (edges == (Qt::LeftEdge | Qt::TopEdge) ||
        edges == (Qt::RightEdge | Qt::BottomEdge))
    {
        this->setCursor(Qt::SizeFDiagCursor);
        if (container != nullptr)
        {
            container->setCursor(Qt::SizeFDiagCursor);
        }
    }
    else if (edges == (Qt::RightEdge | Qt::TopEdge) ||
             edges == (Qt::LeftEdge | Qt::BottomEdge))
    {
        this->setCursor(Qt::SizeBDiagCursor);
        if (container != nullptr)
        {
            container->setCursor(Qt::SizeBDiagCursor);
        }
    }
    else if (edges.testFlag(Qt::LeftEdge) || edges.testFlag(Qt::RightEdge))
    {
        this->setCursor(Qt::SizeHorCursor);
        if (container != nullptr)
        {
            container->setCursor(Qt::SizeHorCursor);
        }
    }
    else if (edges.testFlag(Qt::TopEdge) || edges.testFlag(Qt::BottomEdge))
    {
        this->setCursor(Qt::SizeVerCursor);
        if (container != nullptr)
        {
            container->setCursor(Qt::SizeVerCursor);
        }
    }
    else
    {
        this->unsetCursor();
        if (container != nullptr)
        {
            container->unsetCursor();
        }
    }
}

bool TwitchBadgePickerDialog::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == this->sizeGrip_)
    {
        if (event->type() == QEvent::MouseButtonPress)
        {
            this->userResized_ = true;
        }
        return false;
    }

    if (event->type() == QEvent::Leave && this->resizeEdges_ == Qt::Edges{})
    {
        this->updateResizeCursor({});
        return false;
    }

    if (event->type() == QEvent::HoverMove &&
        this->resizeEdges_ == Qt::Edges{})
    {
        if (auto *widget = qobject_cast<QWidget *>(watched))
        {
            auto *he = static_cast<QHoverEvent *>(event);
            const auto localPos =
                this->mapFrom(widget, he->position().toPoint());
            this->updateResizeCursor(this->resizeEdgesAt(localPos));
        }
        return false;
    }

    if (event->type() == QEvent::MouseButtonPress)
    {
        auto *me = static_cast<QMouseEvent *>(event);
        if (me->button() == Qt::LeftButton)
        {
            const auto localPos =
                this->mapFromGlobal(me->globalPosition().toPoint());
            const auto edges = this->resizeEdgesAt(localPos);
            if (edges != Qt::Edges{})
            {
                this->userResized_ = true;
                if (this->windowHandle() != nullptr &&
                    this->windowHandle()->startSystemResize(edges))
                {
                    return true;
                }
                this->resizeEdges_ = edges;
                this->resizeStartGlobal_ = me->globalPosition().toPoint();
                this->resizeStartGeometry_ = this->geometry();
                return true;
            }
        }
    }
    else if (event->type() == QEvent::MouseMove)
    {
        auto *me = static_cast<QMouseEvent *>(event);
        if (this->resizeEdges_ != Qt::Edges{})
        {
            const auto delta =
                me->globalPosition().toPoint() - this->resizeStartGlobal_;
            QRect nextGeo = this->resizeStartGeometry_;
            const int minW = this->minimumWidth();
            const int minH = this->minimumHeight();

            if (this->resizeEdges_.testFlag(Qt::LeftEdge))
            {
                nextGeo.setLeft(
                    std::min(nextGeo.right() - minW + 1,
                             this->resizeStartGeometry_.left() + delta.x()));
            }
            if (this->resizeEdges_.testFlag(Qt::RightEdge))
            {
                nextGeo.setRight(
                    std::max(nextGeo.left() + minW - 1,
                             this->resizeStartGeometry_.right() + delta.x()));
            }
            if (this->resizeEdges_.testFlag(Qt::TopEdge))
            {
                nextGeo.setTop(
                    std::min(nextGeo.bottom() - minH + 1,
                             this->resizeStartGeometry_.top() + delta.y()));
            }
            if (this->resizeEdges_.testFlag(Qt::BottomEdge))
            {
                nextGeo.setBottom(
                    std::max(nextGeo.top() + minH - 1,
                             this->resizeStartGeometry_.bottom() + delta.y()));
            }
            this->setGeometry(nextGeo);
            return true;
        }
        const auto localPos =
            this->mapFromGlobal(me->globalPosition().toPoint());
        this->updateResizeCursor(this->resizeEdgesAt(localPos));
    }
    else if (event->type() == QEvent::MouseButtonRelease)
    {
        if (this->resizeEdges_ != Qt::Edges{})
        {
            this->resizeEdges_ = {};
            this->updateResizeCursor({});
            return true;
        }
    }

    return DraggablePopup::eventFilter(watched, event);
}

void TwitchBadgePickerDialog::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton)
    {
        const auto edges = this->resizeEdgesAt(event->pos());
        if (edges != Qt::Edges{})
        {
            this->userResized_ = true;
            if (this->windowHandle() != nullptr &&
                this->windowHandle()->startSystemResize(edges))
            {
                event->accept();
                return;
            }
            this->resizeEdges_ = edges;
            this->resizeStartGlobal_ = event->globalPosition().toPoint();
            this->resizeStartGeometry_ = this->geometry();
            event->accept();
            return;
        }
    }
    DraggablePopup::mousePressEvent(event);
}

void TwitchBadgePickerDialog::mouseMoveEvent(QMouseEvent *event)
{
    if (this->resizeEdges_ != Qt::Edges{})
    {
        const auto delta =
            event->globalPosition().toPoint() - this->resizeStartGlobal_;
        QRect nextGeo = this->resizeStartGeometry_;
        const int minW = this->minimumWidth();
        const int minH = this->minimumHeight();
        if (this->resizeEdges_.testFlag(Qt::LeftEdge))
        {
            nextGeo.setLeft(
                std::min(nextGeo.right() - minW + 1,
                         this->resizeStartGeometry_.left() + delta.x()));
        }
        if (this->resizeEdges_.testFlag(Qt::RightEdge))
        {
            nextGeo.setRight(
                std::max(nextGeo.left() + minW - 1,
                         this->resizeStartGeometry_.right() + delta.x()));
        }
        if (this->resizeEdges_.testFlag(Qt::TopEdge))
        {
            nextGeo.setTop(
                std::min(nextGeo.bottom() - minH + 1,
                         this->resizeStartGeometry_.top() + delta.y()));
        }
        if (this->resizeEdges_.testFlag(Qt::BottomEdge))
        {
            nextGeo.setBottom(
                std::max(nextGeo.top() + minH - 1,
                         this->resizeStartGeometry_.bottom() + delta.y()));
        }
        this->setGeometry(nextGeo);
        event->accept();
        return;
    }
    this->updateResizeCursor(this->resizeEdgesAt(event->pos()));
    DraggablePopup::mouseMoveEvent(event);
}

void TwitchBadgePickerDialog::mouseReleaseEvent(QMouseEvent *event)
{
    if (this->resizeEdges_ != Qt::Edges{})
    {
        this->resizeEdges_ = {};
        this->updateResizeCursor({});
        event->accept();
        return;
    }
    DraggablePopup::mouseReleaseEvent(event);
}

void TwitchBadgePickerDialog::showEvent(QShowEvent *event)
{
    DraggablePopup::showEvent(event);
    if (!this->initialFetchDone_)
    {
        QTimer::singleShot(0, this, [this] {
            if (!this->initialFetchDone_)
                this->loadBadges(false);
        });
    }
}

void TwitchBadgePickerDialog::loadBadges(bool force)
{
    if (this->badgesLoading_ && !force)
        return;

    const auto token = this->authTokenOrMessage();
    if (token.isEmpty())
    {
        this->initialFetchDone_ = true;
        this->rebuildContent();
        return;
    }

    this->initialFetchDone_ = true;
    this->badgesLoading_ = true;
    this->setStatus("Loading badges...");
    this->rebuildContent();

    QPointer<TwitchBadgePickerDialog> self = this;
    const auto channelLogin = this->channel_->getName();

    TwitchGql::getChatSettingsBadges(
        channelLogin, token,
        [self](GqlChatSettingsBadges badges) {
            if (!self)
                return;
            self->badgesLoading_ = false;
            self->badgesLoaded_ = true;
            self->badges_ = std::move(badges);
            self->setStatus({});
            self->rebuildContent();
        },
        [self](const QString &error) {
            if (!self)
                return;
            self->badgesLoading_ = false;
            self->setStatus(
                MoltorinoAuth::normalizeAuthError("loading badges", error),
                true);
            self->rebuildContent();
        });
}

void TwitchBadgePickerDialog::rebuildContent()
{
    this->clearContent();

    this->statusLabel_ = new QLabel(this->contentWidget_);
    this->statusLabel_->setObjectName("TwitchBadgePickerStatus");
    this->statusLabel_->setWordWrap(true);
    this->statusLabel_->setAlignment(Qt::AlignCenter);
    this->statusLabel_->hide();
    this->contentLayout_->addWidget(this->statusLabel_);
    this->setStatus(this->statusText_, this->statusIsError_);

    if (this->badgesLoading_ && this->view_ != View::Color &&
        this->view_ != View::Bttv && this->view_ != View::BttvEffects &&
        this->view_ != View::Moltorino && this->view_ != View::Solrino &&
        this->view_ != View::Satorino &&
        this->view_ != View::Moddex &&
        this->view_ != View::Betterino &&
        this->view_ != View::CyexTv &&
        this->view_ != View::CyexPaint &&
        this->view_ != View::CyexDeck &&
        this->view_ != View::TurtegBot &&
        this->view_ != View::Thisge &&
        this->view_ != View::Wydios &&
        this->view_ != View::Chatlee && this->view_ != View::JilChat &&
        this->view_ != View::Bluzyrino && this->view_ != View::DankChat &&
        this->view_ != View::BadgeHQ && this->view_ != View::SevenOverlay &&
        this->view_ != View::SevenTvBadges &&
        this->view_ != View::SevenTvPaints && this->view_ != View::Order &&
        this->view_ != View::JiltvPaints && this->view_ != View::JiltvBadges &&
        this->view_ != View::JiltvFrames && this->view_ != View::JiltvFonts)
    {
        this->setStatus("Loading badges...");
        this->contentLayout_->addStretch(1);
        return;
    }

    if (this->view_ == View::GlobalBadges)
    {
        this->rebuildGlobalBadges();
    }
    else if (this->view_ == View::ChannelBadges)
    {
        this->rebuildChannelBadges();
    }
    else if (this->view_ == View::EventBadges)
    {
        this->rebuildEventBadges();
    }
    else if (this->view_ == View::Moltorino)
    {
        this->rebuildMoltorinoBadges();
    }
    else if (this->view_ == View::Solrino)
    {
        this->rebuildSolrinoBadges();
    }
    else if (this->view_ == View::Satorino)
    {
        this->rebuildSatorino();
    }
    else if (this->view_ == View::Moddex)
    {
        this->rebuildModdex();
    }
    else if (this->view_ == View::Betterino)
    {
        this->rebuildBetterino();
    }
    else if (this->view_ == View::CyexTv)
    {
        this->rebuildCyexTv();
    }
    else if (this->view_ == View::CyexPaint)
    {
        this->rebuildCyexPaint();
    }
    else if (this->view_ == View::CyexDeck)
    {
        this->rebuildCyexDeck();
    }
    else if (this->view_ == View::TurtegBot)
    {
        this->rebuildTurtegBot();
    }
    else if (this->view_ == View::Thisge)
    {
        this->rebuildThisge();
    }
    else if (this->view_ == View::Wydios)
    {
        this->rebuildWydios();
    }
    else if (this->view_ == View::Chatlee)
    {
        this->rebuildChatleeBadges();
    }
    else if (this->view_ == View::JilChat)
    {
        this->rebuildJilChatBadges();
    }
    else if (this->view_ == View::DankChat)
    {
        this->rebuildDankChat();
    }
    else if (this->view_ == View::BadgeHQ)
    {
        this->rebuildBadgeHQBadges();
    }
    else if (this->view_ == View::SevenOverlay)
    {
        this->rebuildSevenOverlayBadges();
    }
    else if (this->view_ == View::Bluzyrino)
    {
        this->rebuildBluzyrinoBadges();
    }
    else if (this->view_ == View::Bttv || this->view_ == View::BttvEffects)
    {
        this->rebuildBttv();
    }
    else if (this->view_ == View::SevenTvBadges ||
             this->view_ == View::SevenTvPaints)
    {
        this->rebuildSevenTv();
    }
    else if (this->view_ == View::JiltvPaints ||
             this->view_ == View::JiltvBadges ||
             this->view_ == View::JiltvFrames ||
             this->view_ == View::JiltvFonts)
    {
        this->rebuildJiltv();
    }
    else if (this->view_ == View::Order)
    {
        this->rebuildOrder();
    }
    else
    {
        this->rebuildColors();
    }

    this->contentLayout_->addStretch(1);
    this->lastBadgeGridColumns_ = this->badgeGridColumns();
    this->applySizeConstraints();
    this->updatePreview();

    if (this->scrollArea_ != nullptr)
    {
        this->scrollArea_->horizontalScrollBar()->setValue(0);
    }
}

void TwitchBadgePickerDialog::rebuildGlobalBadges()
{
    const auto &available = this->badges_.availableGlobal;
    const auto &selected = this->badges_.selectedGlobalBadge;
    const auto needle = this->searchQuery_.trimmed();

    if (available.isEmpty())
    {
        if (!(this->statusIsError_ && !this->statusText_.isEmpty()))
            this->setStatus("No global badges available.");
        return;
    }

    int badgeCount = 0;
    for (const auto &badge : available)
    {
        if (badgeMatchesSearch(badge, needle))
        {
            ++badgeCount;
        }
    }

    const auto labelText =
        badgeCount > 0 ? QStringLiteral("Your Badges (%1)").arg(badgeCount)
                       : QStringLiteral("Your Badges");
    auto *label = new QLabel(labelText, this->contentWidget_);
    label->setObjectName("TwitchBadgePickerSectionLabel");
    this->contentLayout_->addWidget(label);

    const int gridColumns = this->badgeGridColumns();

    auto *gridWidget = new QWidget(this->contentWidget_);
    auto *grid = new QGridLayout(gridWidget);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(BADGE_GRID_SPACING);

    int row = 0;
    int col = 0;

    if (needle.isEmpty())
    {
        auto *noBadgeTile = new NoBadgeTileButton(gridWidget);
        noBadgeTile->setToolTip(QStringLiteral("No Twitch badge"));
        noBadgeTile->setEnabled(!this->actionInFlight_);
        if (selected.setID.isEmpty())
            noBadgeTile->setSelected(true);
        QObject::connect(noBadgeTile, &QPushButton::clicked, this, [this] {
            this->deselectGlobal();
        });
        grid->addWidget(noBadgeTile, row, col);
        col = 1;
    }

    int shown = 0;
    for (const auto &badge : available)
    {
        if (!badgeMatchesSearch(badge, needle))
        {
            continue;
        }

        auto *tile = new BadgeTileButton(badge, gridWidget);
        tile->setEnabled(!this->actionInFlight_);

        if (!selected.setID.isEmpty() && badge.setID == selected.setID &&
            badge.version == selected.version)
            tile->setSelected(true);

        QObject::connect(tile, &QPushButton::clicked, this, [this, badge] {
            this->selectGlobal(badge);
        });
        grid->addWidget(tile, row, col);
        ++shown;
        if (++col >= gridColumns)
        {
            col = 0;
            ++row;
        }
    }

    if (shown == 0 && !needle.isEmpty())
    {
        if (!this->statusIsError_)
        {
            this->setStatus({});
        }
        this->contentLayout_->addWidget(makeEmptyListLabel(
            QStringLiteral("No matching badges."), this->contentWidget_));
        return;
    }

    if (!this->statusIsError_)
    {
        this->setStatus({});
    }

    this->contentLayout_->addWidget(gridWidget);
}

void TwitchBadgePickerDialog::rebuildChannelBadges()
{
    const auto &available = this->badges_.availableChannel;
    const auto &selected = this->badges_.selectedChannelBadge;
    const auto needle = this->searchQuery_.trimmed();
    const auto scale = this->scale();

    auto *toggleButton = new BadgePickerToggleSwitch(this->contentWidget_);
    toggleButton->setChecked(this->badges_.useCustomChannelBadge);
    toggleButton->setEnabled(!this->actionInFlight_);
    toggleButton->updateMetrics(scale);

    QObject::connect(
        toggleButton, &QPushButton::clicked, this, [this](bool checked) {
            if (checked)
            {
                if (!this->badges_.selectedChannelBadge.setID.isEmpty())
                {
                    this->selectChannel(this->badges_.selectedChannelBadge);
                }
                else
                {
                    this->badges_.useCustomChannelBadge = true;
                    this->rebuildContent();
                }
            }
            else
            {
                this->deselectChannel();
            }
        });

    this->contentLayout_->addWidget(
        makeSettingRow("Use Custom Badge for This Channel", toggleButton,
                       this->contentWidget_, scale));

    if (this->badges_.subscriptionTier >= 2000)
    {
        auto *flairButton = new BadgePickerToggleSwitch(this->contentWidget_);
        flairButton->setChecked(!this->badges_.isBadgeModifierHidden);
        flairButton->setEnabled(!this->actionInFlight_);
        flairButton->updateMetrics(scale);

        QObject::connect(flairButton, &QPushButton::clicked, this,
                         [this](bool checked) {
                             this->setFlairHidden(!checked);
                         });

        this->contentLayout_->addWidget(
            makeSettingRow("Badge Flair for Tier 2 and 3 Subscriptions",
                           flairButton, this->contentWidget_, scale));
    }

    if (hasLeadModeratorChoice(this->badges_))
    {
        auto *leadModButton = new BadgePickerToggleSwitch(this->contentWidget_);
        leadModButton->setChecked(usesLeadModeratorBadge(this->badges_));
        leadModButton->setEnabled(!this->actionInFlight_);
        leadModButton->updateMetrics(scale);

        QObject::connect(leadModButton, &QPushButton::clicked, this,
                         [this](bool checked) {
                             const auto *badge = findAuthorityBadge(
                                 this->badges_.authorityBadges,
                                 checked ? QStringLiteral("lead_moderator")
                                         : QStringLiteral("moderator"));
                             if (badge == nullptr)
                             {
                                 return;
                             }
                             this->selectRole(*badge);
                         });

        this->contentLayout_->addWidget(
            makeSettingRow("Lead Moderator Badge", leadModButton,
                           this->contentWidget_, scale));
    }

    if (available.isEmpty())
    {
        if (!(this->statusIsError_ && !this->statusText_.isEmpty()))
            this->setStatus("No channel-specific badges available.");
        return;
    }

    auto *label = new QLabel(
        QStringLiteral("Badges for #%1").arg(this->channel_->getName()),
        this->contentWidget_);
    label->setObjectName("TwitchBadgePickerSectionLabel");
    this->contentLayout_->addWidget(label);

    const int gridColumns = this->badgeGridColumns();

    auto *gridWidget = new QWidget(this->contentWidget_);
    auto *grid = new QGridLayout(gridWidget);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(BADGE_GRID_SPACING);

    int row = 0;
    int col = 0;
    int shown = 0;
    for (const auto &badge : available)
    {
        if (!badgeMatchesSearch(badge, needle))
        {
            continue;
        }

        auto *tile = new BadgeTileButton(badge, gridWidget);
        tile->setEnabled(!this->actionInFlight_ &&
                         this->badges_.useCustomChannelBadge);

        if (!selected.setID.isEmpty() && badge.setID == selected.setID &&
            badge.version == selected.version &&
            this->badges_.useCustomChannelBadge)
            tile->setSelected(true);

        QObject::connect(tile, &QPushButton::clicked, this, [this, badge] {
            this->selectChannel(badge);
        });
        grid->addWidget(tile, row, col);
        ++shown;
        if (++col >= gridColumns)
        {
            col = 0;
            ++row;
        }
    }

    if (shown == 0)
    {
        if (needle.isEmpty())
        {
            this->setStatus("No channel-specific badges available.");
        }
        else
        {
            if (!this->statusIsError_)
            {
                this->setStatus({});
            }
            this->contentLayout_->addWidget(makeEmptyListLabel(
                QStringLiteral("No matching badges."), this->contentWidget_));
        }
        return;
    }

    if (!this->statusIsError_)
    {
        this->setStatus({});
    }

    this->contentLayout_->addWidget(gridWidget);
}

void TwitchBadgePickerDialog::loadEventBadges(bool force)
{
    if (this->eventBadgesLoading_)
        return;

    // cache de 10 minutos
    if (!force && this->eventBadgesLoaded_ &&
        this->eventBadgesCacheTime_.secsTo(QDateTime::currentDateTimeUtc()) <
            600)
        return;

    this->eventBadgesLoading_ = true;
    this->rebuildContent();

    QPointer<TwitchBadgePickerDialog> self = this;

    NetworkRequest("https://api.catquery.com/eventBadges")
        .onSuccess([self](const NetworkResult &result) {
            if (!self)
                return;
            self->eventBadgesLoading_ = false;
            self->eventBadgesLoaded_ = true;
            self->eventBadgesCacheTime_ = QDateTime::currentDateTimeUtc();
            self->eventBadgesCache_.clear();

            const auto arr =
                result.parseJsonValue().toObject().value("badges").toArray();
            for (const auto &val : arr)
            {
                const auto obj = val.toObject();
                EventBadge b;
                b.id = obj.value("id").toString();
                b.name = obj.value("name").toString();
                b.imageUrl = obj.value("imageUrl").toString();
                b.streamDatabaseUrl = obj.value("streamdatabaseUrl").toString();
                b.startAt = QDateTime::fromString(
                    obj.value("startAt").toString(), Qt::ISODate);
                b.endAt = QDateTime::fromString(obj.value("endAt").toString(),
                                                Qt::ISODate);
                if (!obj.value("free").isNull())
                    b.free = obj.value("free").toBool();
                self->eventBadgesCache_.push_back(b);
            }
            self->setStatus({});
            self->rebuildContent();
        })
        .onError([self](const NetworkResult &) {
            if (!self)
                return;
            self->eventBadgesLoading_ = false;
            self->setStatus("Failed to load event badges.", true);
            self->rebuildContent();
        })
        .execute();
}

void TwitchBadgePickerDialog::rebuildEventBadges()
{
    if (this->eventBadgesLoading_)
    {
        this->setStatus("Loading event badges...");
        return;
    }

    if (!this->eventBadgesLoaded_)
    {
        this->setStatus("No data loaded.");
        return;
    }

    const auto now = QDateTime::currentDateTimeUtc();
    const auto needle = this->searchQuery_.trimmed();

    // set de IDs que o usuário já tem
    QSet<QString> ownedIds;
    for (const auto &b : this->badges_.availableGlobal)
        ownedIds.insert(b.setID);

    QVector<EventBadge> missing, comingSoon;
    for (const auto &b : this->eventBadgesCache_)
    {
        if (!needle.isEmpty() &&
            !b.name.contains(needle, Qt::CaseInsensitive) &&
            !b.id.contains(needle, Qt::CaseInsensitive))
            continue;

        if (b.startAt > now)
            comingSoon.push_back(b);
        else if (b.endAt > now && !ownedIds.contains(b.id))
            missing.push_back(b);
    }

    // The one that ends next first; coming ones by start, then end
    std::ranges::stable_sort(missing, {}, &EventBadge::endAt);
    std::ranges::stable_sort(comingSoon, [](const auto &a, const auto &b) {
        return std::tie(a.startAt, a.endAt) < std::tie(b.startAt, b.endAt);
    });

    auto makeTile = [&](const EventBadge &badge, bool showPriceLabel,
                        QWidget *parent) -> QWidget * {
        GqlBadge gql;
        gql.setID = badge.id;
        gql.title = badge.name;
        gql.image2x = badge.imageUrl;
        BadgeTileButton *tile = nullptr;

        // tooltip com info da badge
        QString tip = badge.name;
        if (badge.endAt.isValid())
            tip += QStringLiteral("\nEnds: %1")
                       .arg(badge.endAt.toLocalTime().toString(
                           "MMM d, yyyy hh:mm"));
        if (badge.startAt.isValid() && badge.startAt > now)
            tip += QStringLiteral("\nStarts: %1")
                       .arg(badge.startAt.toLocalTime().toString(
                           "MMM d, yyyy hh:mm"));
        if (badge.free.has_value())
            tip += badge.free.value() ? "\nFree" : "\nPaid";
        if (!showPriceLabel)
        {
            tile = new BadgeTileButton(gql, parent);
            tile->setToolTip(tip);
            if (!badge.streamDatabaseUrl.isEmpty())
            {
                const auto url = badge.streamDatabaseUrl;
                QObject::connect(tile, &QPushButton::clicked, this, [url] {
                    openWebUrl(QUrl(url));
                });
            }
            return tile;
        }

        auto *cell = new QWidget(parent);
        auto *layout = new QVBoxLayout(cell);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(2);

        tile = new BadgeTileButton(gql, cell);
        tile->setToolTip(tip);
        if (!badge.streamDatabaseUrl.isEmpty())
        {
            const auto url = badge.streamDatabaseUrl;
            QObject::connect(tile, &QPushButton::clicked, this, [url] {
                openWebUrl(QUrl(url));
            });
        }
        layout->addWidget(tile, 0, Qt::AlignHCenter);

        auto *priceLabel = new QLabel(cell);
        priceLabel->setObjectName("TwitchBadgePickerEventBadgePrice");
        priceLabel->setAlignment(Qt::AlignHCenter);
        priceLabel->setText(badge.free.has_value()
                                ? (badge.free.value() ? "Free" : "Paid")
                                : QString());
        priceLabel->setFixedHeight(
            scaledMetric(this->scale(), /*base*/ 14, /*minimum*/ 10));
        layout->addWidget(priceLabel);

        return cell;
    };

    const int gridColumns = this->badgeGridColumns();

    auto makeGrid = [&](const QVector<EventBadge> &badges,
                        bool showPriceLabel) {
        auto *gridWidget = new QWidget(this->contentWidget_);
        auto *grid = new QGridLayout(gridWidget);
        grid->setContentsMargins(0, 0, 0, 0);
        grid->setSpacing(BADGE_GRID_SPACING);
        int row = 0;
        int col = 0;
        for (const auto &badge : badges)
        {
            auto *tile = makeTile(badge, showPriceLabel, gridWidget);
            grid->addWidget(tile, row, col);
            if (++col >= gridColumns)
            {
                col = 0;
                ++row;
            }
        }
        this->contentLayout_->addWidget(gridWidget);
    };

    if (!missing.isEmpty())
    {
        auto *label =
            new QLabel("Missing (Available Now)", this->contentWidget_);
        label->setObjectName("TwitchBadgePickerSectionLabel");
        this->contentLayout_->addWidget(label);
        makeGrid(missing, true);
    }

    if (!comingSoon.isEmpty())
    {
        auto *label = new QLabel("Coming Soon", this->contentWidget_);
        label->setObjectName("TwitchBadgePickerSectionLabel");
        this->contentLayout_->addWidget(label);
        makeGrid(comingSoon, true);
    }

    if (missing.isEmpty() && comingSoon.isEmpty())
    {
        if (needle.isEmpty())
            this->setStatus("You already have all available event badges!");
        else
            this->setStatus("No event badges match your search.");
    }
    else if (!this->statusIsError_)
    {
        this->setStatus({});
    }
}

void TwitchBadgePickerDialog::switchView(View view)
{
    this->view_ = view;
    this->globalTabButton_->setChecked(view == View::GlobalBadges);
    this->channelTabButton_->setChecked(view == View::ChannelBadges);
    this->eventTabButton_->setChecked(view == View::EventBadges);
    this->colorTabButton_->setChecked(view == View::Color);
    this->orderTabButton_->setChecked(view == View::Order);
    this->bttvTabButton_->setChecked(view == View::Bttv);
    this->bttvEffectTabButton_->setChecked(view == View::BttvEffects);
    this->moltorinoTabButton_->setChecked(view == View::Moltorino);
    this->solrinoTabButton_->setChecked(view == View::Solrino);
    this->satorinoTabButton_->setChecked(view == View::Satorino);
    this->moddexTabButton_->setChecked(view == View::Moddex);
    this->betterinoTabButton_->setChecked(view == View::Betterino);
    this->cyexTvTabButton_->setChecked(view == View::CyexTv);
    this->cyexPaintTabButton_->setChecked(view == View::CyexPaint);
    this->cyexDeckTabButton_->setChecked(view == View::CyexDeck);
    this->turtegBotTabButton_->setChecked(view == View::TurtegBot);
    this->thisgeTabButton_->setChecked(view == View::Thisge);
    this->wydiosTabButton_->setChecked(view == View::Wydios);
    this->chatleeTabButton_->setChecked(view == View::Chatlee);
    this->jilChatTabButton_->setChecked(view == View::JilChat);
    this->bluzyrinoTabButton_->setChecked(view == View::Bluzyrino);
    this->dankChatTabButton_->setChecked(view == View::DankChat);
    this->badgeHQTabButton_->setChecked(view == View::BadgeHQ);
    this->sevenOverlayTabButton_->setChecked(view == View::SevenOverlay);
    this->sevenTvBadgeTabButton_->setChecked(view == View::SevenTvBadges);
    this->sevenTvPaintTabButton_->setChecked(view == View::SevenTvPaints);
    this->jiltvPaintTabButton_->setChecked(view == View::JiltvPaints);
    this->jiltvBadgeTabButton_->setChecked(view == View::JiltvBadges);
    this->jiltvFrameTabButton_->setChecked(view == View::JiltvFrames);
    this->jiltvFontTabButton_->setChecked(view == View::JiltvFonts);
    this->updateSearchVisibility();

    if (view == View::EventBadges)
    {
        this->loadEventBadges(false);
    }
    else if (view == View::Moltorino)
    {
        this->loadMoltorinoBadges(false);
    }
    else if (view == View::Solrino)
    {
        this->loadSolrinoBadges(false);
    }
    else if (view == View::Satorino)
    {
        this->loadSatorino(false);
    }
    else if (view == View::Moddex)
    {
        this->loadModdex(false);
    }
    else if (view == View::Betterino)
    {
        this->loadBetterino(false);
    }
    else if (view == View::CyexTv || view == View::CyexPaint)
    {
        this->loadCyexTv(false);
    }
    else if (view == View::CyexDeck)
    {
        this->loadCyexDeck(false);
    }
    else if (view == View::TurtegBot)
    {
        this->loadTurtegBot(false);
    }
    else if (view == View::Thisge)
    {
        this->loadThisge(false);
    }
    else if (view == View::Wydios)
    {
        this->loadWydios(false);
    }
    else if (view == View::Chatlee)
    {
        this->loadChatleeBadges(false);
    }
    else if (view == View::JilChat)
    {
        this->loadJilChatBadges(false);
    }
    else if (view == View::Bttv || view == View::BttvEffects)
    {
        this->loadBttv(false);
    }
    else if (view == View::DankChat)
    {
        this->loadDankChat(false);
    }
    else if (view == View::BadgeHQ)
    {
        this->loadBadgeHQBadges(false);
    }
    else if (view == View::SevenOverlay)
    {
        this->loadSevenOverlayBadges(false);
    }
    else if (view == View::SevenTvBadges || view == View::SevenTvPaints)
    {
        this->loadSevenTv(false);
    }
    else if (view == View::JiltvPaints || view == View::JiltvBadges ||
             view == View::JiltvFrames || view == View::JiltvFonts)
    {
        this->loadJiltv(false);
    }

    this->rebuildContent();
}

void TwitchBadgePickerDialog::updateSearchVisibility()
{
    if (this->searchRowWidget_ != nullptr)
    {
        this->searchRowWidget_->setVisible(
            this->view_ != View::Color && this->view_ != View::Bttv &&
            this->view_ != View::DankChat && this->view_ != View::Order);
    }
}

void TwitchBadgePickerDialog::rebuildOrder()
{
    const auto scale = this->scale();

    auto *header = new QWidget(this->contentWidget_);
    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(0, 0, 0, 0);
    auto *hint =
        new QLabel("Drag badges into place. Use the eye to hide one.", header);
    hint->setObjectName("TwitchBadgePickerSectionLabel");
    auto *reset = new QPushButton("Reset", header);
    reset->setObjectName("TwitchBadgePickerApplyButton");
    reset->setCursor(Qt::PointingHandCursor);
    reset->setToolTip("Restore the usual badge order and show every badge");
    reset->setEnabled(ownbadges::isCustomized());
    headerLayout->addWidget(hint, 1);
    headerLayout->addWidget(reset);
    this->contentLayout_->addWidget(header);

    QObject::connect(reset, &QPushButton::clicked, this, [this] {
        ownbadges::reset();
        this->rebuildContent();
    });

    // Twitch's badges as the user has them in this channel
    const auto entries = ownbadges::entries(
        this->channel_ != nullptr ? this->channel_->getName() : QString{});
    auto *list = new QListWidget(this->contentWidget_);
    list->setObjectName("TwitchBadgePickerOrderList");
    list->setDragDropMode(QAbstractItemView::InternalMove);
    list->setDefaultDropAction(Qt::MoveAction);
    list->setDragDropOverwriteMode(false);
    list->setMouseTracking(true);
    auto *delegate = new BadgeOrderDelegate(list);
    delegate->uiScale = scale;
    list->setItemDelegate(delegate);

    for (const auto &entry : entries)
    {
        auto *item = new QListWidgetItem(entry.label, list);
        item->setData(ORDER_KEY_ROLE, entry.key);
        item->setData(ORDER_VISIBLE_ROLE, entry.visible);
        item->setToolTip(entry.visible ? "Visible in chat" : "Hidden in chat");
        item->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled |
                       Qt::ItemIsDragEnabled);
        // kept in the list so its place is saved with the others
        item->setHidden(!entry.available);
    }
    // All rows without scrollbars of its own: the page scrolls, and long
    // names are cut off at the side instead of scrolling sideways
    list->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setTextElideMode(Qt::ElideRight);
    int rowsHeight = 0;
    for (int row = 0; row < list->count(); ++row)
    {
        if (!list->item(row)->isHidden())
        {
            rowsHeight += list->sizeHintForRow(row);
        }
    }
    list->setFixedHeight(rowsHeight + (2 * list->frameWidth()));
    this->contentLayout_->addWidget(list);

    // The list is what is saved: its rows in their order
    const auto saveRows = [list, reset] {
        std::vector<ownbadges::Entry> rows;
        rows.reserve(static_cast<size_t>(list->count()));
        for (int row = 0; row < list->count(); ++row)
        {
            const auto *item = list->item(row);
            rows.push_back({
                .key = item->data(ORDER_KEY_ROLE).toString(),
                .label = item->text(),
                .visible = item->data(ORDER_VISIBLE_ROLE).toBool(),
            });
        }
        ownbadges::save(rows);
        reset->setEnabled(true);
    };
    delegate->visibilityChanged = [saveRows](const QString &, bool) {
        saveRows();
    };
    QObject::connect(list->model(), &QAbstractItemModel::rowsMoved, list,
                     saveRows);

    auto *everyone = new QCheckBox("Use this order for everyone's badges",
                                   this->contentWidget_);
    everyone->setToolTip(
        "Sorts the badges of other users' messages like yours too. Hidden "
        "badges stay hidden only on your own messages.");
    everyone->setChecked(getSettings()->ownBadgeOrderForEveryone);
    QObject::connect(everyone, &QCheckBox::toggled, this, [](bool checked) {
        getSettings()->ownBadgeOrderForEveryone = checked;
        // the messages already there are sorted again
        getApp()->getWindows()->forceLayoutChannelViews();
    });
    this->contentLayout_->addWidget(everyone);

    auto *note = new QLabel(
        "This only changes how you see the badges, others still see them in "
        "their usual order.",
        this->contentWidget_);
    note->setWordWrap(true);
    this->contentLayout_->addWidget(note);
}

void TwitchBadgePickerDialog::rebuildColors()
{
    const auto user = getApp()->getAccounts()->twitch.getCurrent();
    if (user->isAnon())
    {
        this->setStatus("You must be logged in to change your color.", true);
        return;
    }

    const auto currentColor = user->color();
    const auto currentHex = currentColor.isValid()
                                ? currentColor.name(QColor::HexRgb).toUpper()
                                : QString{};
    const auto selectedPreset = helixColorNameFromDisplayHex(currentHex);

    auto *label = new QLabel("Twitch color", this->contentWidget_);
    label->setObjectName("TwitchBadgePickerSectionLabel");

    const int gridColumns = this->badgeGridColumns();

    auto *gridWidget = new QWidget(this->contentWidget_);
    auto *grid = new QGridLayout(gridWidget);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(BADGE_GRID_SPACING);

    int row = 0;
    int col = 0;
    for (const auto &name : VALID_HELIX_COLORS)
    {
        const auto hex = helixColorDisplayHex(name);
        if (hex.isEmpty())
        {
            continue;
        }

        auto *tile = new ColorTileButton(
            QColor(hex), formatHelixColorLabel(name), gridWidget);
        tile->setEnabled(!this->actionInFlight_);
        if (selectedPreset && *selectedPreset == name)
        {
            tile->setSelected(true);
        }

        QObject::connect(tile, &QPushButton::clicked, this, [this, name] {
            this->selectColor(name);
        });

        grid->addWidget(tile, row, col);
        if (++col >= gridColumns)
        {
            col = 0;
            ++row;
        }
    }

    auto *customRow = new QWidget(this->contentWidget_);
    customRow->setObjectName("TwitchBadgePickerCustomColorRow");
    auto *customLayout = new QHBoxLayout(customRow);
    customLayout->setContentsMargins(0, 0, 0, 0);
    customLayout->setSpacing(scaledMetric(this->scale(), 6, 4));

    const int controlHeight = scaledMetric(this->scale(), 28, 22);
    const auto scale = this->scale();

    auto *hexInput = new QLineEdit(customRow);
    hexInput->setObjectName("TwitchBadgePickerHexInput");
    hexInput->setPlaceholderText("#RRGGBB");
    hexInput->setToolTip("A color of your own needs Twitch Turbo or Prime. "
                         "The colors beneath work for everyone.");
    hexInput->setFixedWidth(scaledMetric(this->scale(), 96, 72));
    hexInput->setMaxLength(7);
    hexInput->setFixedHeight(controlHeight);
    hexInput->setFont(
        getApp()->getFonts()->getFont(FontStyle::ChatMediumMono, scale));
    hexInput->setValidator(new QRegularExpressionValidator(
        QRegularExpression(QStringLiteral("^#?[0-9A-Fa-f]{0,6}$")), hexInput));
    if (!selectedPreset && !currentHex.isEmpty())
    {
        hexInput->setText(currentHex);
    }

    QColor swatchColor(QStringLiteral("#808080"));
    if (!selectedPreset && !currentHex.isEmpty())
    {
        swatchColor = QColor(currentHex);
    }

    auto *colorButton = new ColorButton(swatchColor, customRow);
    colorButton->setFixedSize(controlHeight, controlHeight);
    // only shows the color: it is chosen in the field beneath
    colorButton->setEnabled(false);

    auto updatePreview = [colorButton, hexInput] {
        const auto text = normalizeCustomHexInput(hexInput->text());
        if (isValidCustomHexColor(text))
        {
            colorButton->setColor(QColor(text));
        }
        else
        {
            colorButton->setColor(QColor(0, 0, 0, 0));
        }
    };
    updatePreview();

    auto *applyButton = new QPushButton("Apply", customRow);
    applyButton->setObjectName("TwitchBadgePickerApplyButton");
    applyButton->setCursor(Qt::PointingHandCursor);
    applyButton->setFixedHeight(controlHeight);
    applyButton->setFont(
        getApp()->getFonts()->getFont(FontStyle::UiMedium, scale));

    auto updateApplyState = [this, applyButton, hexInput] {
        applyButton->setEnabled(
            !this->actionInFlight_ &&
            isValidCustomHexColor(normalizeCustomHexInput(hexInput->text())));
    };
    updateApplyState();

    auto *picker = new InlineColorPicker(this->contentWidget_);
    picker->setFixedHeight(scaledMetric(this->scale(), 190, 130));
    picker->setEnabled(!this->actionInFlight_);
    picker->setColor(swatchColor);
    picker->colorChanged = [hexInput](const QColor &color) {
        hexInput->setText(color.name(QColor::HexRgb).toUpper());
    };
    QObject::connect(
        hexInput, &QLineEdit::textChanged, customRow,
        [hexInput, picker, updatePreview, updateApplyState] {
            const auto raw = hexInput->text();
            const auto normalized = normalizeCustomHexInput(raw);
            // a color that was typed moves the picker; one that comes from
            // the picker doesn't, or it would jump while being dragged
            if (!picker->dragging() && isValidCustomHexColor(normalized))
            {
                picker->setColor(QColor(normalized));
            }
            if (normalized != raw)
            {
                const auto cursor = hexInput->cursorPosition();
                const auto addedPrefix =
                    !raw.startsWith('#') && normalized.startsWith('#');
                hexInput->blockSignals(true);
                hexInput->setText(normalized);
                hexInput->setCursorPosition(cursor + (addedPrefix ? 1 : 0));
                hexInput->blockSignals(false);
            }
            updatePreview();
            updateApplyState();
        });
    QObject::connect(
        applyButton, &QPushButton::clicked, this, [this, hexInput] {
            const auto text = normalizeCustomHexInput(hexInput->text());
            if (!isValidCustomHexColor(text))
            {
                this->setStatus("Enter a valid hex color (#RRGGBB).", true);
                this->rebuildContent();
                return;
            }
            this->selectColor(text);
        });

    customLayout->addWidget(label, 1);
    customLayout->addWidget(colorButton, 0, Qt::AlignVCenter);
    customLayout->addWidget(hexInput, 0);
    customLayout->addWidget(applyButton, 0, Qt::AlignVCenter);
    this->contentLayout_->addWidget(customRow);
    this->contentLayout_->addWidget(picker);
    // the colors everyone can use
    this->contentLayout_->addWidget(gridWidget);

    if (!selectedPreset && !currentHex.isEmpty() && !this->statusIsError_)
    {
        this->setStatus({});
    }
}

void TwitchBadgePickerDialog::selectColor(const QString &color)
{
    const auto user = getApp()->getAccounts()->twitch.getCurrent();
    if (user->isAnon())
    {
        this->setStatus("You must be logged in to change your color.", true);
        this->rebuildContent();
        return;
    }

    auto colorString = color.trimmed();
    if (colorString.isEmpty())
    {
        return;
    }

    cleanHelixColorName(colorString);

    this->actionInFlight_ = true;
    this->rebuildContent();

    QPointer<TwitchBadgePickerDialog> self = this;
    getHelix()->updateUserChatColor(
        user->getUserId(), colorString,
        [self, colorString, user, channel{this->channel_}] {
            if (!self)
                return;
            self->actionInFlight_ = false;
            self->setStatus({});

            if (colorString.startsWith('#'))
            {
                user->setColor(QColor(colorString));
            }
            else
            {
                const auto hex = helixColorDisplayHex(colorString);
                if (!hex.isEmpty())
                {
                    user->setColor(QColor(hex));
                }
            }

            channel->addSystemMessage(
                QStringLiteral("Your color has been changed to %1.")
                    .arg(colorString));
            self->rebuildContent();
        },
        [self, colorString](auto error, auto message) {
            if (!self)
                return;
            self->actionInFlight_ = false;

            QString errorMessage =
                QStringLiteral("Failed to change color to %1 - ")
                    .arg(colorString);

            switch (error)
            {
                case HelixUpdateUserChatColorError::UserMissingScope: {
                    errorMessage +=
                        "Missing required scope. Re-login with your "
                        "account and try again.";
                }
                break;

                case HelixUpdateUserChatColorError::InvalidColor: {
                    errorMessage +=
                        QStringLiteral("Color must be one of Twitch's "
                                       "supported colors (%1) or a "
                                       "hex code (#000000) if you "
                                       "have Turbo or Prime.")
                            .arg(VALID_HELIX_COLORS.join(", "));
                }
                break;

                case HelixUpdateUserChatColorError::Forwarded: {
                    errorMessage += message + ".";
                }
                break;

                case HelixUpdateUserChatColorError::Unknown:
                default: {
                    errorMessage += "An unknown error has occurred.";
                }
                break;
            }

            self->setStatus(errorMessage, true);
            self->rebuildContent();
        });
}

void TwitchBadgePickerDialog::clearContent()
{
    // Its tile is about to go away.
    if (auto &tooltip = tileTooltip(); !tooltip.isNull())
    {
        tooltip->hide();
    }
    this->statusLabel_ = nullptr;
    while (auto *item = this->contentLayout_->takeAt(0))
    {
        if (auto *widget = item->widget())
        {
            widget->hide();
            widget->setParent(nullptr);
            widget->deleteLater();
        }
        delete item;
    }
}

void TwitchBadgePickerDialog::setStatus(const QString &text, bool error)
{
    this->statusText_ = text;
    this->statusIsError_ = error;
    if (!this->statusLabel_)
        return;
    this->statusLabel_->setText(text);
    this->statusLabel_->setVisible(!text.isEmpty());
    auto muted = this->theme->window.text;
    muted.setAlpha(150);
    const auto color =
        error ? QStringLiteral("#ff9e9e") : muted.name(QColor::HexArgb);
    this->statusLabel_->setStyleSheet(QStringLiteral("color: %1;").arg(color));
}

void TwitchBadgePickerDialog::applyPreviewDialogWidth(int contentPixelWidth)
{
    if (this->userResized_)
    {
        this->applySizeConstraints();
        return;
    }

    const auto scale = this->scale();
    const int chrome = contentHorizontalChrome(scale);
    // Wide enough for the preview and for every tab label
    int targetPixelWidth =
        std::max({int(DEFAULT_DIALOG_SIZE.width() * scale),
                  contentPixelWidth + chrome, this->tabRowsWidth()});

    if (const auto *screen = QGuiApplication::primaryScreen())
    {
        const int maxWidth = screen->availableGeometry().width() * 9 / 10;
        targetPixelWidth = std::min(targetPixelWidth, maxWidth);
    }

    const int scaleIndependentWidth =
        std::max(this->scaleIndependentWidth(),
                 std::max(DEFAULT_DIALOG_SIZE.width(),
                          int(std::ceil(float(targetPixelWidth) / scale))));

    if (this->scaleIndependentWidth() != scaleIndependentWidth)
    {
        this->setScaleIndependentWidth(scaleIndependentWidth);
    }

    this->applySizeConstraints();
}

void TwitchBadgePickerDialog::updatePreview()
{
    if (this->previewView_ == nullptr || this->previewWidget_ == nullptr)
    {
        return;
    }

    const auto user = getApp()->getAccounts()->twitch.getCurrent();
    const bool showPreview = user && !user->isAnon();
    this->previewWidget_->setVisible(showPreview);

    if (!showPreview)
    {
        this->previewView_->clearMessage();
        return;
    }

    const auto message = this->buildPreviewMessage();
    const int contentWidth = measureMessageContentWidth(
        message, this->scale(), float(this->devicePixelRatioF()));
    // Room for the profile picture next to the message
    const int avatarWidth =
        this->previewAvatar_ == nullptr
            ? 0
            : this->previewAvatar_->width() + scaledMetric(this->scale(), 6, 3);
    this->applyPreviewDialogWidth(contentWidth + avatarWidth);
    this->previewView_->setWidth(contentWidth);
    if (this->previewAvatar_ != nullptr)
    {
        this->previewAvatar_->update();
    }
    this->previewView_->setFullMessage(message);
}

MessagePtr TwitchBadgePickerDialog::buildPreviewMessage() const
{
    if (this->channel_ == nullptr)
    {
        return nullptr;
    }

    const auto user = getApp()->getAccounts()->twitch.getCurrent();
    if (user->isAnon())
    {
        return nullptr;
    }

    const QString userId = user->getUserId();
    const QString loginName = user->getUserName();
    const QString displayName =
        resolveSelfDisplayName(userId, loginName, this->channel_);
    const QColor userColor = user->color();
    const std::optional<QColor> color =
        userColor.isValid() ? std::optional(userColor) : std::nullopt;

    return MessageBuilder::makeSelfBadgePreviewMessage(
        this->channel_, userId, loginName, displayName, color,
        collectPreviewBadges(this->badges_, this->channel_, userId),
        toBadgePreviewFallbacks(gqlBadgeLookup(this->badges_)));
}

void TwitchBadgePickerDialog::selectGlobal(const GqlBadge &badge)
{
    if (badge.setID.isEmpty())
    {
        this->deselectGlobal();
        return;
    }

    const auto token = this->authTokenOrMessage();
    if (token.isEmpty())
        return;

    const auto previous = this->badges_.selectedGlobalBadge;
    this->badges_.selectedGlobalBadge = badge;
    this->actionInFlight_ = true;
    this->rebuildContent();
    this->updatePreview();

    QPointer<TwitchBadgePickerDialog> self = this;
    TwitchGql::selectGlobalBadge(
        badge.setID, badge.version, token,
        [self, badge] {
            if (!self)
                return;
            self->actionInFlight_ = false;
            self->badges_.selectedGlobalBadge = badge;
            self->channel_->addSystemMessage(
                QStringLiteral("Global badge set to: %1").arg(badge.title));
            self->rebuildContent();
        },
        [self, previous](const QString &error) {
            if (!self)
                return;
            self->actionInFlight_ = false;
            self->badges_.selectedGlobalBadge = previous;
            self->setStatus(
                MoltorinoAuth::normalizeAuthError("selecting badge", error),
                true);
            self->rebuildContent();
        });
}

void TwitchBadgePickerDialog::deselectGlobal()
{
    if (this->badges_.selectedGlobalBadge.setID.isEmpty())
        return;

    const auto token = this->authTokenOrMessage();
    if (token.isEmpty())
        return;

    const auto previous = this->badges_.selectedGlobalBadge;
    this->badges_.selectedGlobalBadge = {};
    this->actionInFlight_ = true;
    this->rebuildContent();
    this->updatePreview();

    QPointer<TwitchBadgePickerDialog> self = this;
    TwitchGql::deselectGlobalBadge(
        token,
        [self] {
            if (!self)
                return;
            self->actionInFlight_ = false;
            self->badges_.selectedGlobalBadge = {};
            self->channel_->addSystemMessage(
                QStringLiteral("Global badge cleared."));
            self->rebuildContent();
        },
        [self, previous](const QString &error) {
            if (!self)
                return;
            self->actionInFlight_ = false;
            self->badges_.selectedGlobalBadge = previous;
            self->setStatus(
                MoltorinoAuth::normalizeAuthError("deselecting badge", error),
                true);
            self->rebuildContent();
        });
}

void TwitchBadgePickerDialog::selectChannel(const GqlBadge &badge)
{
    const auto token = this->authTokenOrMessage();
    if (token.isEmpty())
        return;

    this->badges_.selectedChannelBadge = badge;
    this->badges_.useCustomChannelBadge = true;
    this->actionInFlight_ = true;
    this->rebuildContent();
    this->updatePreview();

    QPointer<TwitchBadgePickerDialog> self = this;
    const auto channelId = this->channel_->roomId();

    TwitchGql::selectChannelBadge(
        badge.setID, badge.version, channelId, token,
        [self, badge] {
            if (!self)
                return;
            self->actionInFlight_ = false;
            self->badges_.selectedChannelBadge = badge;
            self->badges_.useCustomChannelBadge = true;
            self->channel_->addSystemMessage(
                QStringLiteral("Channel badge set to: %1").arg(badge.title));
            self->rebuildContent();
        },
        [self](const QString &error) {
            if (!self)
                return;
            self->actionInFlight_ = false;
            self->setStatus(
                MoltorinoAuth::normalizeAuthError("selecting badge", error),
                true);
            self->rebuildContent();
        });
}

void TwitchBadgePickerDialog::selectRole(const GqlBadge &badge)
{
    const auto token = this->authTokenOrMessage();
    if (token.isEmpty())
        return;

    this->badges_.selectedAuthorityBadge = badge;
    this->actionInFlight_ = true;
    this->rebuildContent();
    this->updatePreview();

    QPointer<TwitchBadgePickerDialog> self = this;
    const auto channelId = this->channel_->roomId();

    TwitchGql::selectRoleBadge(
        badge.setID, badge.version, channelId, token,
        [self, badge] {
            if (!self)
                return;
            self->actionInFlight_ = false;
            self->badges_.selectedAuthorityBadge = badge;
            self->channel_->addSystemMessage(
                QStringLiteral("Role badge set to: %1").arg(badge.title));
            self->rebuildContent();
        },
        [self](const QString &error) {
            if (!self)
                return;
            self->actionInFlight_ = false;
            self->setStatus(MoltorinoAuth::normalizeAuthError(
                                "selecting role badge", error),
                            true);
            self->rebuildContent();
        });
}

void TwitchBadgePickerDialog::deselectChannel()
{
    const auto token = this->authTokenOrMessage();
    if (token.isEmpty())
        return;

    this->badges_.useCustomChannelBadge = false;
    this->actionInFlight_ = true;
    this->rebuildContent();
    this->updatePreview();

    QPointer<TwitchBadgePickerDialog> self = this;
    const auto channelId = this->channel_->roomId();

    TwitchGql::deselectChannelBadge(
        channelId, token,
        [self] {
            if (!self)
                return;
            self->actionInFlight_ = false;
            self->badges_.useCustomChannelBadge = false;
            self->channel_->addSystemMessage(
                QStringLiteral("Channel badge disabled."));
            self->rebuildContent();
        },
        [self](const QString &error) {
            if (!self)
                return;
            self->actionInFlight_ = false;
            self->setStatus(
                MoltorinoAuth::normalizeAuthError("deselecting badge", error),
                true);
            self->rebuildContent();
        });
}

void TwitchBadgePickerDialog::setFlairHidden(bool hidden)
{
    const auto token = this->authTokenOrMessage();
    if (token.isEmpty())
        return;

    this->badges_.isBadgeModifierHidden = hidden;
    this->actionInFlight_ = true;
    this->rebuildContent();
    this->updatePreview();

    QPointer<TwitchBadgePickerDialog> self = this;

    TwitchGql::setBadgeModifierHidden(
        hidden, token,
        [self](bool actual) {
            if (!self)
                return;
            self->actionInFlight_ = false;
            self->badges_.isBadgeModifierHidden = actual;
            self->channel_->addSystemMessage(
                actual ? QStringLiteral("Badge flair hidden.")
                       : QStringLiteral("Badge flair shown."));
            self->rebuildContent();
        },
        [self](const QString &error) {
            if (!self)
                return;
            self->actionInFlight_ = false;
            self->setStatus(MoltorinoAuth::normalizeAuthError(
                                "updating badge flair", error),
                            true);
            self->rebuildContent();
        });
}

void TwitchBadgePickerDialog::refreshStyle()
{
    auto *fonts = getApp()->getFonts();
    const auto rawScale = this->scale();
    const auto effectiveScale = rawScale;
    const int radius = modernstyle::controlRadius(rawScale);
    const int inputPaddingX = std::max(4, int(5 * effectiveScale));
    const int inputMinHeight = std::max(14, int(20 * effectiveScale));
    const int scrollbarWidth = std::max(3, int(4 * effectiveScale));
    const int scrollbarRadius = std::max(1, int(2 * effectiveScale));
    const int scrollbarMinHeight = std::max(12, int(16 * effectiveScale));

    this->headerTitleLabel_->setFont(
        fonts->getFont(FontStyle::UiMediumBold, rawScale * 1.2F));
    const auto tabFont = fonts->getFont(FontStyle::UiMedium, effectiveScale);
    for (auto *tabButton :
         this->findChildren<QPushButton *>("TwitchBadgePickerTab"))
    {
        tabButton->setFont(tabFont);
    }
    if (this->searchInput_ != nullptr)
    {
        this->searchInput_->setFont(
            fonts->getFont(FontStyle::UiMedium, effectiveScale));
    }
    const int customColorHeight = scaledMetric(effectiveScale, 28, 22);
    for (auto *hexInput : this->contentWidget_->findChildren<QLineEdit *>(
             "TwitchBadgePickerHexInput"))
    {
        hexInput->setFixedHeight(customColorHeight);
        hexInput->setFont(
            fonts->getFont(FontStyle::ChatMediumMono, effectiveScale));
    }
    for (auto *applyButton : this->contentWidget_->findChildren<QPushButton *>(
             "TwitchBadgePickerApplyButton"))
    {
        applyButton->setFixedHeight(customColorHeight);
        applyButton->setFont(
            fonts->getFont(FontStyle::UiMedium, effectiveScale));
    }
    for (auto *colorButton :
         this->contentWidget_->findChildren<ColorButton *>(QString()))
    {
        if (colorButton->parent() &&
            colorButton->parent()->objectName() ==
                QStringLiteral("TwitchBadgePickerCustomColorRow"))
        {
            colorButton->setFixedSize(customColorHeight, customColorHeight);
        }
    }

    const int rowPaddingX = scaledMetric(effectiveScale, 8, 4);
    const int rowPaddingY = scaledMetric(effectiveScale, 6, 3);
    const int rowSpacing = scaledMetric(effectiveScale, 8, 4);
    for (auto *row : this->contentWidget_->findChildren<QWidget *>(
             "TwitchBadgePickerSettingRow"))
    {
        if (auto *rowLayout = qobject_cast<QHBoxLayout *>(row->layout()))
        {
            rowLayout->setContentsMargins(rowPaddingX, rowPaddingY, rowPaddingX,
                                          rowPaddingY);
            rowLayout->setSpacing(rowSpacing);
        }
    }
    for (auto *label : this->contentWidget_->findChildren<QLabel *>(
             "TwitchBadgePickerSettingLabel"))
    {
        label->setFont(fonts->getFont(FontStyle::UiMedium, effectiveScale));
    }
    for (auto *button : this->contentWidget_->findChildren<QPushButton *>(
             "TwitchBadgePickerToggleSwitch"))
    {
        static_cast<BadgePickerToggleSwitch *>(button)->updateMetrics(rawScale);
    }

    if (this->sizeGrip_ != nullptr)
    {
        const int gripSize = scaledMetric(rawScale, 14, 12);
        this->sizeGrip_->setFixedSize(gripSize, gripSize);
        this->sizeGrip_->move(this->width() - gripSize,
                              this->height() - gripSize);
        this->sizeGrip_->raise();
    }

    const int hMargin = contentHorizontalMargin(rawScale);
    const int vMargin = std::max(3, int(5 * rawScale));
    this->headerWidget_->layout()->setContentsMargins(0, 0, 0, 0);
    this->mainLayout_->setContentsMargins(hMargin, vMargin, hMargin, vMargin);
    this->contentLayout_->setContentsMargins(
        0, scaledMetric(effectiveScale, 7, 4), 0,
        scaledMetric(effectiveScale, 8, 4));
    this->contentLayout_->setSpacing(scaledMetric(effectiveScale, 7, 4));
    if (auto *sep = this->findChild<QWidget *>(
            QStringLiteral("TwitchBadgePickerDialogSeparator")))
    {
        sep->setFixedHeight(scaledSeparatorHeight(rawScale));
    }

    const auto *theme = this->theme;
    auto textColor = theme->window.text;
    auto mutedColor = textColor;
    mutedColor.setAlpha(160);
    const auto bg = theme->window.background.name();
    const auto text = textColor.name(QColor::HexArgb);
    const auto border = theme->splits.header.border.name();
    const auto muted = mutedColor.name(QColor::HexArgb);
    const auto inputBg = theme->splits.input.background.name();
    const auto focusedBorder = theme->splits.header.focusedBorder.name();
    const auto hoverBg =
        theme->isLightTheme()
            ? theme->splits.input.background.darker(104).name()
            : theme->splits.input.background.lighter(108).name();

    this->closeButton_->setColor(textColor);

    auto style =
        QStringLiteral(R"(
        QWidget#TwitchBadgePickerDialogRoot {
            background: %1;
            color: %2;
        }
        QWidget#TwitchBadgePickerHeader {
            background: transparent;
        }
        QWidget#TwitchBadgePickerPreview {
            background: %5;
            border: 1px solid %3;
            border-radius: %6px;
            padding: 4px 6px;
        }
        QFrame#TwitchBadgePickerDialogSeparator,
        QWidget#TwitchBadgePickerDialogSeparator {
            background: %3;
        }
        QScrollArea#TwitchBadgePickerScrollArea {
            background: transparent;
            border: 0;
        }
        QWidget#TwitchBadgePickerDialogContent {
            background: transparent;
            color: %2;
        }
        QLabel#TwitchBadgePickerTitle {
            color: %2;
            font-weight: 700;
        }
        QLabel#TwitchBadgePickerSectionLabel {
            color: %2;
            font-weight: 600;
            padding-top: 4px;
        }
        QLabel#TwitchBadgePickerEventBadgePrice {
            color: %4;
            font-size: 10px;
            font-weight: 600;
        }
        QLabel#TwitchBadgePickerStatus,
        QLabel#TwitchBadgePickerEmpty {
            color: %4;
        }
        QScrollBar:vertical {
            width: %10px;
            background: transparent;
            margin: 0;
        }
        QScrollBar::handle:vertical {
            background: %3;
            min-height: %12px;
            border-radius: %11px;
        }
        QScrollBar::add-line:vertical,
        QScrollBar::sub-line:vertical,
        QScrollBar::add-page:vertical,
        QScrollBar::sub-page:vertical {
            background: transparent;
            height: 0;
        }
        QPushButton#TwitchBadgePickerTab {
            background: %5;
            color: %2;
            border: 1px solid %3;
            border-radius: %6px;
            padding: 3px 10px;
        }
        QPushButton#TwitchBadgePickerTab:checked {
            background: #9146ff;
            color: #ffffff;
            border-color: #9146ff;
        }
        QPushButton#TwitchBadgePickerTab:hover:!checked {
            background: %8;
            border-color: %7;
        }
        QLineEdit#TwitchBadgePickerSearch {
            background: %5;
            color: %2;
            border: 1px solid %3;
            border-radius: %6px;
            padding: 0 %9px;
            min-height: %13px;
        }
        QLineEdit#TwitchBadgePickerSearch:focus {
            border-color: %7;
        }
        QLineEdit#TwitchBadgePickerHexInput {
            background: %5;
            color: %2;
            border: 1px solid %3;
            border-radius: %6px;
            padding: 0 %9px;
            min-height: %13px;
        }
        QLineEdit#TwitchBadgePickerHexInput:focus {
            border-color: %7;
        }
        QPushButton#TwitchBadgePickerApplyButton {
            background: #9146ff;
            color: #ffffff;
            border: 1px solid #9146ff;
            border-radius: %6px;
            padding: 0 14px;
            min-height: %13px;
            font-weight: 600;
        }
        QPushButton#TwitchBadgePickerApplyButton:hover:enabled {
            background: #a970ff;
            border-color: #a970ff;
        }
        QPushButton#TwitchBadgePickerApplyButton:disabled {
            background: %5;
            color: %4;
            border-color: %3;
            font-weight: 400;
        }
        QWidget#TwitchBadgePickerCustomColorRow {
            background: transparent;
        }
        QWidget#TwitchBadgePickerSettingRow {
            background: %5;
            border: 1px solid %3;
            border-radius: %6px;
        }
        QLabel#TwitchBadgePickerSettingLabel {
            color: %2;
        }
    )")
            .arg(bg, text, border, muted, inputBg, QString::number(radius),
                 focusedBorder, hoverBg, QString::number(inputPaddingX),
                 QString::number(scrollbarWidth),
                 QString::number(scrollbarRadius),
                 QString::number(scrollbarMinHeight),
                 QString::number(inputMinHeight));
    if (modernstyle::enabled())
    {
        const auto colors = modernstyle::colors(*theme);
        style += QStringLiteral(R"(
        QPushButton#TwitchBadgePickerTab {
            background: %1; border-color: %1; padding: 4px 10px;
        }
        QPushButton#TwitchBadgePickerTab:hover:!checked {
            background: %2; border-color: %2;
        }
        QPushButton#TwitchBadgePickerTab:checked,
        QPushButton#TwitchBadgePickerApplyButton {
            background: %3; color: %4; border-color: %3;
        }
        QPushButton#TwitchBadgePickerApplyButton:hover:enabled {
            background: %3; border-color: %3;
        }
        QWidget#TwitchBadgePickerSettingRow {
            background: %1; border-color: %1;
        }
        QWidget#TwitchBadgePickerPreview {
            background: %5; border-color: %5;
        }
    )")
                     .arg(colors.surface.name(), colors.surfaceHover.name(),
                          colors.text.name(), colors.base.name(),
                          theme->messages.backgrounds.regular.name());
    }
    this->setStyleSheet(style);
}

int TwitchBadgePickerDialog::tabRowsWidth() const
{
    if (this->tabRows_ == nullptr)
    {
        return 0;
    }
    int widest = 0;
    for (int i = 0; i < this->tabRows_->count(); ++i)
    {
        const auto *row = this->tabRows_->itemAt(i)->layout();
        if (row == nullptr)
        {
            continue;
        }
        int width = 0;
        int buttons = 0;
        for (int j = 0; j < row->count(); ++j)
        {
            if (const auto *button = row->itemAt(j)->widget())
            {
                width += button->sizeHint().width();
                ++buttons;
            }
        }
        width += std::max(0, buttons - 1) * row->spacing();
        widest = std::max(widest, width);
    }
    const auto margins = this->mainLayout_->contentsMargins();
    return widest + margins.left() + margins.right();
}

void TwitchBadgePickerDialog::applySizeConstraints()
{
    const auto scale = this->scale();
    int minW = std::max(std::max(1, int(DEFAULT_DIALOG_SIZE.width() * scale)),
                        this->tabRowsWidth());
    if (const auto *screen = QGuiApplication::primaryScreen())
    {
        const int maxWidth = screen->availableGeometry().width() * 9 / 10;
        minW = std::min(minW, maxWidth);
    }
    const int minH = std::max(1, int(280 * scale));

    this->setMinimumSize(minW, minH);
    this->setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);

    if (this->width() < minW || this->height() < minH)
    {
        this->resize(std::max(this->width(), minW),
                     std::max(this->height(), minH));
    }
}

void TwitchBadgePickerDialog::loadMoltorinoBadges(bool force)
{
    if (this->moltorinoLoading_ || (this->moltorinoLoaded_ && !force))
    {
        return;
    }

    const auto token = this->authTokenOrMessage();
    if (token.isEmpty())
    {
        this->rebuildContent();
        return;
    }

    this->moltorinoLoading_ = true;
    this->setStatus("Loading Moltorino badges...");
    this->rebuildContent();

    const QPointer<TwitchBadgePickerDialog> self = this;
    const auto fail = [self](const NetworkResult &result) {
        if (!self)
        {
            return;
        }
        self->moltorinoLoading_ = false;
        self->setStatus(QStringLiteral("Could not load Moltorino badges: %1")
                            .arg(result.formatError()),
                        true);
        self->rebuildContent();
    };

    // All badges first, then which ones the user owns and picked.
    NetworkRequest(QString::fromLatin1(MOLTORINO_BADGES_URL))
        .timeout(15000)
        .onSuccess([self, token, fail](const NetworkResult &list) {
            if (!self)
            {
                return;
            }
            const auto badges = list.parseJson().value("badges").toArray();

            NetworkRequest(QString::fromLatin1(MOLTORINO_PROFILE_URL))
                .header("Authorization", "OAuth " + token.toUtf8())
                .header("Accept", "application/json")
                .timeout(15000)
                .onSuccess([self, badges](const NetworkResult &result) {
                    if (!self)
                    {
                        return;
                    }
                    const auto root = result.parseJson();
                    auto profile = root.value("profile").toObject();
                    if (profile.isEmpty())
                    {
                        profile = root;
                    }

                    // Owned badges, as ids or objects with an id.
                    auto assigned = profile.value("assignedBadges").toArray();
                    if (assigned.isEmpty())
                    {
                        assigned = root.value("assignedBadges").toArray();
                    }
                    QSet<QString> owned;
                    for (const auto &value : std::as_const(assigned))
                    {
                        owned.insert(
                            value.isObject()
                                ? value.toObject().value("id").toString()
                                : value.toString());
                    }

                    self->moltorinoBadges_.clear();
                    for (const auto &value : badges)
                    {
                        const auto badge = value.toObject();
                        const auto id = badge.value("id").toString();
                        const auto images = badge.value("images").toObject();
                        if (id.isEmpty())
                        {
                            continue;
                        }
                        const bool isOwned = owned.contains(id);
                        // Unlisted badges only show up for people who own them.
                        if (!isOwned && !badge.value("listed").toBool(true))
                        {
                            continue;
                        }
                        self->moltorinoBadges_.push_back({
                            .badge =
                                {
                                    .id = id,
                                    .setID = id,
                                    .title =
                                        badge.value("tooltip").toString(id),
                                    .description =
                                        badge.value("description").toString(),
                                    .image1x = images.value("1x").toString(),
                                    .image2x = images.value("2x").toString(),
                                    .image4x = images.value("3x").toString(),
                                },
                            .owned = isOwned,
                        });
                    }
                    // Owned badges first, like in Moltorino.
                    std::ranges::stable_partition(self->moltorinoBadges_,
                                                  [](const auto &option) {
                                                      return option.owned;
                                                  });

                    self->moltorinoProfile_ = profile;
                    self->moltorinoSelected_ =
                        profile.value("selectedBadge").toString();
                    self->moltorinoLoading_ = false;
                    self->moltorinoLoaded_ = true;
                    self->setStatus({});
                    self->rebuildContent();
                })
                .onError(fail)
                .execute();
        })
        .onError(fail)
        .execute();
}

void TwitchBadgePickerDialog::rebuildMoltorinoBadges()
{
    if (this->moltorinoLoading_ || !this->moltorinoLoaded_)
    {
        return;
    }

    const auto needle = this->searchQuery_.trimmed();
    auto *label = new QLabel("Moltorino badge", this->contentWidget_);
    label->setObjectName("TwitchBadgePickerSectionLabel");
    this->contentLayout_->addWidget(label);

    const int gridColumns = this->badgeGridColumns();
    auto *gridWidget = new QWidget(this->contentWidget_);
    auto *grid = new QGridLayout(gridWidget);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(BADGE_GRID_SPACING);

    int row = 0;
    int col = 0;
    const auto next = [&] {
        if (++col >= gridColumns)
        {
            col = 0;
            ++row;
        }
    };

    if (needle.isEmpty())
    {
        auto *noBadgeTile = new NoBadgeTileButton(gridWidget);
        noBadgeTile->setToolTip(QStringLiteral("No Moltorino badge"));
        noBadgeTile->setEnabled(!this->actionInFlight_);
        noBadgeTile->setSelected(this->moltorinoSelected_.isEmpty());
        QObject::connect(noBadgeTile, &QPushButton::clicked, this, [this] {
            this->selectMoltorino({});
        });
        grid->addWidget(noBadgeTile, row, col);
        next();
    }

    int shown = 0;
    for (const auto &option : std::as_const(this->moltorinoBadges_))
    {
        if (!badgeMatchesSearch(option.badge, needle))
        {
            continue;
        }

        auto *tile = new BadgeTileButton(option.badge, gridWidget);
        tile->setSelected(option.badge.id == this->moltorinoSelected_);
        if (option.owned)
        {
            tile->setEnabled(!this->actionInFlight_);
            QObject::connect(tile, &QPushButton::clicked, this,
                             [this, id = option.badge.id] {
                                 this->selectMoltorino(id);
                             });
        }
        else
        {
            // Not unlocked: shown dimmed for a preview, like in Moltorino.
            tile->setEnabled(false);
            tile->setToolTip(option.badge.title + QStringLiteral(" (locked)"));
            auto *dim = new QGraphicsOpacityEffect(tile);
            dim->setOpacity(0.35);
            tile->setGraphicsEffect(dim);
        }
        grid->addWidget(tile, row, col);
        ++shown;
        next();
    }

    if (shown == 0 && !needle.isEmpty())
    {
        this->contentLayout_->addWidget(makeEmptyListLabel(
            QStringLiteral("No matching badges."), this->contentWidget_));
        return;
    }

    this->contentLayout_->addWidget(gridWidget);
}

void TwitchBadgePickerDialog::rebuildSolrinoBadges()
{
    if (this->solrinoLoading_ || !this->solrinoLoaded_)
    {
        return;
    }

    const auto needle = this->searchQuery_.trimmed();
    auto *label = new QLabel("Solrino badge", this->contentWidget_);
    label->setObjectName("TwitchBadgePickerSectionLabel");
    this->contentLayout_->addWidget(label);

    const int gridColumns = this->badgeGridColumns();
    auto *gridWidget = new QWidget(this->contentWidget_);
    auto *grid = new QGridLayout(gridWidget);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(BADGE_GRID_SPACING);

    int row = 0;
    int col = 0;
    const auto next = [&] {
        if (++col >= gridColumns)
        {
            col = 0;
            ++row;
        }
    };

    if (needle.isEmpty())
    {
        auto *noBadgeTile = new NoBadgeTileButton(gridWidget);
        noBadgeTile->setToolTip(QStringLiteral("No Solrino badge"));
        noBadgeTile->setEnabled(!this->actionInFlight_);
        noBadgeTile->setSelected(this->solrinoSelected_.isEmpty());
        QObject::connect(noBadgeTile, &QPushButton::clicked, this, [this] {
            this->selectSolrino({});
        });
        grid->addWidget(noBadgeTile, row, col);
        next();
    }

    int shown = 0;
    for (const auto &option : std::as_const(this->solrinoBadges_))
    {
        if (!badgeMatchesSearch(option.badge, needle))
        {
            continue;
        }

        auto *tile = new BadgeTileButton(option.badge, gridWidget);
        tile->setSelected(option.badge.id == this->solrinoSelected_);
        if (option.owned)
        {
            tile->setEnabled(!this->actionInFlight_);
            QObject::connect(tile, &QPushButton::clicked, this,
                             [this, id = option.badge.id] {
                                 this->selectSolrino(id);
                             });
        }
        else
        {
            // Not unlocked: shown dimmed for a preview, like in Solrino.
            tile->setEnabled(false);
            tile->setToolTip(option.badge.title + QStringLiteral(" (locked)"));
            auto *dim = new QGraphicsOpacityEffect(tile);
            dim->setOpacity(0.35);
            tile->setGraphicsEffect(dim);
        }
        grid->addWidget(tile, row, col);
        ++shown;
        next();
    }

    if (shown == 0 && !needle.isEmpty())
    {
        this->contentLayout_->addWidget(makeEmptyListLabel(
            QStringLiteral("No matching badges."), this->contentWidget_));
        return;
    }

    this->contentLayout_->addWidget(gridWidget);
}

void TwitchBadgePickerDialog::loadSolrinoBadges(bool force)
{
    if (this->solrinoLoading_ || (this->solrinoLoaded_ && !force))
    {
        return;
    }

    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (account->isAnon())
    {
        this->setStatus(QStringLiteral("Log in with Twitch to pick a Solrino "
                                       "badge."),
                        true);
        this->rebuildContent();
        return;
    }

    this->solrinoLoading_ = true;
    this->setStatus("Loading Solrino badges...");
    this->rebuildContent();

    const QPointer<TwitchBadgePickerDialog> self = this;
    const auto fail = [self](const NetworkResult &result) {
        if (!self)
        {
            return;
        }
        self->solrinoLoading_ = false;
        self->setStatus(QStringLiteral("Could not load Solrino badges: %1")
                            .arg(result.formatError()),
                        true);
        self->rebuildContent();
    };

    QUrl profileUrl(QString::fromLatin1(SOLRINO_PROFILE_URL));
    profileUrl.setQuery(QUrlQuery{{"userId", account->getUserId()}});

    // All badges first, then which ones the user owns and picked.
    NetworkRequest(QString::fromLatin1(SOLRINO_BADGES_URL))
        .timeout(15000)
        .onSuccess([self, profileUrl, fail](const NetworkResult &list) {
            if (!self)
            {
                return;
            }
            const auto badges = list.parseJson().value("badges").toArray();

            NetworkRequest(profileUrl)
                .header("Accept", "application/json")
                .timeout(15000)
                .onSuccess([self, badges](const NetworkResult &result) {
                    if (!self)
                    {
                        return;
                    }
                    const auto root = result.parseJson();
                    const auto profile = root.value("profile").toObject();

                    QSet<QString> owned;
                    const auto assigned =
                        root.value("assignedBadges").toArray();
                    for (const auto &value : assigned)
                    {
                        owned.insert(
                            value.isObject()
                                ? value.toObject().value("id").toString()
                                : value.toString());
                    }

                    self->solrinoBadges_.clear();
                    for (const auto &value : badges)
                    {
                        const auto badge = value.toObject();
                        const auto id = badge.value("id").toString();
                        const auto images = badge.value("images").toObject();
                        if (id.isEmpty())
                        {
                            continue;
                        }
                        const bool isOwned = owned.contains(id);
                        // Unlisted badges only show up for people who own them.
                        if (!isOwned && !badge.value("listed").toBool(true))
                        {
                            continue;
                        }
                        self->solrinoBadges_.push_back({
                            .badge =
                                {
                                    .id = id,
                                    .setID = id,
                                    .title =
                                        badge.value("tooltip").toString(id),
                                    .description =
                                        badge.value("description").toString(),
                                    .image1x = images.value("1x").toString(),
                                    .image2x = images.value("2x").toString(),
                                    .image4x = images.value("3x").toString(),
                                },
                            .owned = isOwned,
                        });
                    }
                    std::ranges::stable_partition(self->solrinoBadges_,
                                                  [](const auto &option) {
                                                      return option.owned;
                                                  });

                    self->solrinoProfile_ = profile;
                    self->solrinoSelected_ =
                        profile.value("selectedBadge").toString();
                    self->solrinoLoading_ = false;
                    self->solrinoLoaded_ = true;
                    self->setStatus({});
                    self->rebuildContent();
                })
                .onError(fail)
                .execute();
        })
        .onError(fail)
        .execute();
}

void TwitchBadgePickerDialog::rebuildChatleeBadges()
{
    if (this->chatleeLoading_ || !this->chatleeLoaded_)
    {
        return;
    }

    const auto needle = this->searchQuery_.trimmed();
    auto *label = new QLabel("Chatlee badge", this->contentWidget_);
    label->setObjectName("TwitchBadgePickerSectionLabel");
    this->contentLayout_->addWidget(label);

    const int gridColumns = this->badgeGridColumns();
    auto *gridWidget = new QWidget(this->contentWidget_);
    auto *grid = new QGridLayout(gridWidget);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(BADGE_GRID_SPACING);

    int row = 0;
    int col = 0;
    const auto next = [&] {
        if (++col >= gridColumns)
        {
            col = 0;
            ++row;
        }
    };

    if (needle.isEmpty())
    {
        auto *noBadgeTile = new NoBadgeTileButton(gridWidget);
        noBadgeTile->setToolTip(QStringLiteral("No Chatlee badge"));
        noBadgeTile->setEnabled(!this->actionInFlight_);
        noBadgeTile->setSelected(this->chatleeSelected_.isEmpty());
        QObject::connect(noBadgeTile, &QPushButton::clicked, this, [this] {
            this->selectChatlee({});
        });
        grid->addWidget(noBadgeTile, row, col);
        next();
    }

    int shown = 0;
    for (const auto &option : std::as_const(this->chatleeBadges_))
    {
        if (!badgeMatchesSearch(option.badge, needle))
        {
            continue;
        }
        auto *tile = new BadgeTileButton(option.badge, gridWidget);
        tile->setSelected(option.badge.id == this->chatleeSelected_);
        tile->setEnabled(!this->actionInFlight_);
        QObject::connect(tile, &QPushButton::clicked, this,
                         [this, id = option.badge.id] {
                             this->selectChatlee(id);
                         });
        grid->addWidget(tile, row, col);
        ++shown;
        next();
    }

    if (shown == 0)
    {
        this->contentLayout_->addWidget(makeEmptyListLabel(
            needle.isEmpty()
                ? QStringLiteral("You don't have any Chatlee badges yet. Get "
                                 "them on chatlee.lol.")
                : QStringLiteral("No matching badges."),
            this->contentWidget_));
        if (!needle.isEmpty())
        {
            return;
        }
    }

    this->contentLayout_->addWidget(gridWidget);
}

void TwitchBadgePickerDialog::loadChatleeBadges(bool force)
{
    if (this->chatleeLoading_ || (this->chatleeLoaded_ && !force))
    {
        return;
    }

    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (account->isAnon())
    {
        this->setStatus(QStringLiteral("Log in with Twitch to pick a Chatlee "
                                       "badge."),
                        true);
        this->rebuildContent();
        return;
    }

    this->chatleeLoading_ = true;
    this->setStatus("Loading Chatlee badges...");
    this->rebuildContent();

    const QPointer<TwitchBadgePickerDialog> self = this;
    // Every badge the account owns, and which one it wears
    NetworkRequest(QStringLiteral("https://api.chatlee.lol/api/chatlee/badges/"
                                  "user/") +
                   account->getUserId())
        .header("Accept", "application/json")
        .header("User-Agent", ChatleeBadges::userAgent())
        .timeout(15000)
        .onSuccess([self](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            self->chatleeBadges_.clear();
            self->chatleeSelected_.clear();
            const auto badges = result.parseJsonArray();
            for (const auto &value : badges)
            {
                const auto badge = value.toObject();
                const auto slug = badge.value("badge_id").toString();
                const auto image = badge.value("image_url").toString();
                if (slug.isEmpty() || image.isEmpty())
                {
                    continue;
                }
                if (badge.value("active").toBool())
                {
                    self->chatleeSelected_ = slug;
                }
                self->chatleeBadges_.push_back({
                    .badge =
                        {
                            .id = slug,
                            .setID = slug,
                            .title = badge.value("name").toString(slug),
                            .description = {},
                            .image1x = image,
                            .image2x = image,
                            .image4x = image,
                        },
                    .owned = true,
                });
            }
            self->chatleeLoading_ = false;
            self->chatleeLoaded_ = true;
            self->setStatus({});
            self->rebuildContent();
        })
        .onError([self](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            self->chatleeLoading_ = false;
            self->setStatus(QStringLiteral("Could not load Chatlee badges: %1")
                                .arg(result.formatError()),
                            true);
            self->rebuildContent();
        })
        .execute();
}

void TwitchBadgePickerDialog::selectChatlee(const QString &slug)
{
    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (account->isAnon())
    {
        return;
    }

    const auto previous = this->chatleeSelected_;
    this->chatleeSelected_ = slug;
    this->actionInFlight_ = true;
    this->rebuildContent();

    // Chatlee asks Twitch who the token belongs to, so it can only change
    // the user's own badge
    const QJsonObject body =
        slug.isEmpty() ? QJsonObject{{"type", "none"}}
                       : QJsonObject{{"type", "custom"}, {"badge_id", slug}};

    const QPointer<TwitchBadgePickerDialog> self = this;
    NetworkRequest(QStringLiteral("https://api.chatlee.lol/api/chatlee/badges/"
                                  "me/active"),
                   NetworkRequestType::Put)
        .header("Authorization", "Bearer " + account->getOAuthToken().toUtf8())
        .header("Accept", "application/json")
        .header("User-Agent", ChatleeBadges::userAgent())
        .json(body)
        .timeout(15000)
        .onSuccess([self, slug](const NetworkResult &) {
            if (!self)
            {
                return;
            }
            self->actionInFlight_ = false;
            self->channel_->addSystemMessage(
                slug.isEmpty()
                    ? QStringLiteral("Chatlee badge cleared.")
                    : QStringLiteral("Chatlee badge set to: %1").arg(slug));
            self->rebuildContent();
            // So the chat shows it right away, not with the next minute
            getApp()->getChatleeBadges()->load();
        })
        .onError([self, previous](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            self->actionInFlight_ = false;
            self->chatleeSelected_ = previous;
            self->setStatus(
                QStringLiteral("Could not change the Chatlee badge: %1")
                    .arg(result.formatError()),
                true);
            self->chatleeLoaded_ = false;
            self->loadChatleeBadges(true);
        })
        .execute();
}

namespace {

/// The badges of a BadgeHQ slot ("badge" or "staff"): what is owned and
/// which one is worn.
QVector<GqlBadge> parseBadgeHQSlot(const QJsonObject &slot, QString &selected)
{
    QVector<GqlBadge> options;
    selected = slot.value("selected").toString();
    for (const auto &value : slot.value("owned").toArray())
    {
        const auto owned = value.toObject();
        const auto id = owned.value("id").toString();
        const auto image = owned.value("image").toString();
        if (id.isEmpty() || !image.startsWith(u"https://"))
        {
            continue;
        }
        options.push_back({
            .id = id,
            .setID = id,
            .title = owned.value("title").toString(id),
            .description = owned.value("description").toString(),
            .image1x = image,
            .image2x = image,
            .image4x = image,
        });
    }
    return options;
}

}  // namespace

void TwitchBadgePickerDialog::addBadgeHQSlot(
    const QString &title, const QString &noneTooltip,
    const QVector<GqlBadge> &options, const QString &selected,
    const std::function<void(const QString &)> &select)
{
    const auto needle = this->searchQuery_.trimmed();
    auto *label = new QLabel(title, this->contentWidget_);
    label->setObjectName("TwitchBadgePickerSectionLabel");
    this->contentLayout_->addWidget(label);

    const int gridColumns = this->badgeGridColumns();
    auto *gridWidget = new QWidget(this->contentWidget_);
    auto *grid = new QGridLayout(gridWidget);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(BADGE_GRID_SPACING);

    int row = 0;
    int col = 0;
    const auto next = [&] {
        if (++col >= gridColumns)
        {
            col = 0;
            ++row;
        }
    };

    if (needle.isEmpty())
    {
        auto *noBadgeTile = new NoBadgeTileButton(gridWidget);
        noBadgeTile->setToolTip(noneTooltip);
        noBadgeTile->setEnabled(!this->actionInFlight_);
        noBadgeTile->setSelected(selected.isEmpty());
        QObject::connect(noBadgeTile, &QPushButton::clicked, this, [select] {
            select({});
        });
        grid->addWidget(noBadgeTile, row, col);
        next();
    }

    int shown = 0;
    for (const auto &badge : options)
    {
        if (!badgeMatchesSearch(badge, needle))
        {
            continue;
        }
        auto *tile = new BadgeTileButton(badge, gridWidget);
        tile->setSelected(badge.id == selected);
        tile->setEnabled(!this->actionInFlight_);
        QObject::connect(tile, &QPushButton::clicked, this,
                         [select, id = badge.id] {
                             select(id);
                         });
        grid->addWidget(tile, row, col);
        ++shown;
        next();
    }

    if (shown == 0 && !needle.isEmpty())
    {
        this->contentLayout_->addWidget(makeEmptyListLabel(
            QStringLiteral("No matching badges."), this->contentWidget_));
        return;
    }

    this->contentLayout_->addWidget(gridWidget);
}

void TwitchBadgePickerDialog::rebuildBadgeHQBadges()
{
    if (this->badgeHQLoading_ || !this->badgeHQLoaded_)
    {
        return;
    }

    if (this->badgeHQBadges_.isEmpty() && this->badgeHQStaff_.isEmpty())
    {
        this->contentLayout_->addWidget(makeEmptyListLabel(
            QStringLiteral("You don't have any BadgeHQ badges yet. Get them "
                           "on badgehq.xyz."),
            this->contentWidget_));
        return;
    }

    if (!this->badgeHQBadges_.isEmpty())
    {
        this->addBadgeHQSlot(QStringLiteral("BadgeHQ badge"),
                             QStringLiteral("No BadgeHQ badge"),
                             this->badgeHQBadges_, this->badgeHQSelected_,
                             [this](const QString &id) {
                                 this->selectBadgeHQ(id);
                             });
    }

    // Developers and contributors wear their staff badge in a slot of its own
    if (!this->badgeHQStaff_.isEmpty())
    {
        this->addBadgeHQSlot(QStringLiteral("BadgeHQ staff badge"),
                             QStringLiteral("No staff badge"),
                             this->badgeHQStaff_, this->badgeHQStaffSelected_,
                             [this](const QString &id) {
                                 this->selectBadgeHQStaff(id);
                             });
    }

    // Mega Supporters pick which of their supporter badges move
    if (!this->badgeHQAnimated_.isEmpty())
    {
        auto *label =
            new QLabel(QStringLiteral("Animated badges"), this->contentWidget_);
        label->setObjectName("TwitchBadgePickerSectionLabel");
        this->contentLayout_->addWidget(label);
        for (auto it = this->badgeHQAnimated_.cbegin();
             it != this->badgeHQAnimated_.cend(); ++it)
        {
            QString title = it.key();
            for (const auto &badge : std::as_const(this->badgeHQBadges_))
            {
                if (badge.id == it.key())
                {
                    title = badge.title;
                    break;
                }
            }
            auto *check = new QCheckBox(title, this->contentWidget_);
            check->setChecked(it.value());
            check->setEnabled(!this->actionInFlight_);
            QObject::connect(check, &QCheckBox::toggled, this,
                             [this, id = it.key()](bool on) {
                                 this->setBadgeHQAnimated(id, on);
                             });
            this->contentLayout_->addWidget(check);
        }
    }
}

void TwitchBadgePickerDialog::loadBadgeHQBadges(bool force)
{
    if (this->badgeHQLoading_ || (this->badgeHQLoaded_ && !force))
    {
        return;
    }

    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (account->isAnon())
    {
        this->setStatus(QStringLiteral("Log in with Twitch to pick a BadgeHQ "
                                       "badge."),
                        true);
        this->rebuildContent();
        return;
    }

    this->badgeHQLoading_ = true;
    this->setStatus("Loading BadgeHQ badges...");
    this->rebuildContent();

    const QPointer<TwitchBadgePickerDialog> self = this;
    // Every badge the account owns, and which ones it wears
    NetworkRequest(
        QStringLiteral("https://www.badgehq.xyz/api/v1/users/twitch/") +
        account->getUserId())
        .header("Accept", "application/json")
        .timeout(15000)
        .onSuccess([self](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            self->applyBadgeHQUser(result.parseJson());
            self->badgeHQLoading_ = false;
            self->badgeHQLoaded_ = true;
            self->setStatus({});
            self->rebuildContent();
        })
        .onError([self](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            self->badgeHQLoading_ = false;
            self->setStatus(QStringLiteral("Could not load BadgeHQ badges: %1")
                                .arg(result.formatError()),
                            true);
            self->rebuildContent();
        })
        .execute();
}

void TwitchBadgePickerDialog::applyBadgeHQUser(const QJsonObject &user)
{
    this->badgeHQBadges_ = parseBadgeHQSlot(user.value("badge").toObject(),
                                            this->badgeHQSelected_);
    this->badgeHQStaff_ = parseBadgeHQSlot(user.value("staff").toObject(),
                                           this->badgeHQStaffSelected_);
    this->badgeHQAnimated_.clear();
    const auto animated = user.value("animated").toObject();
    for (auto it = animated.begin(); it != animated.end(); ++it)
    {
        this->badgeHQAnimated_.insert(it.key(), it.value().toBool());
    }
}

void TwitchBadgePickerDialog::putBadgeHQ(const QJsonObject &body,
                                         const QString &doneMessage)
{
    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (account->isAnon())
    {
        return;
    }

    this->actionInFlight_ = true;
    this->rebuildContent();

    // BadgeHQ asks Twitch who the token belongs to, so it can only change
    // the user's own badges
    const QPointer<TwitchBadgePickerDialog> self = this;
    const auto userId = account->getUserId();
    NetworkRequest(QStringLiteral("https://www.badgehq.xyz/api/v1/users/"
                                  "twitch/") +
                       userId + QStringLiteral("/badge"),
                   NetworkRequestType::Put)
        .header("Authorization", "Bearer " + account->getOAuthToken().toUtf8())
        .header("Accept", "application/json")
        .json(body)
        .timeout(15000)
        .onSuccess([self, doneMessage, userId](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            self->actionInFlight_ = false;
            // The answer is the user as it is now
            self->applyBadgeHQUser(result.parseJson());
            self->channel_->addSystemMessage(doneMessage);
            self->rebuildContent();
            // BadgeHQ caches its list for a few minutes, so the chat shows
            // the pick right away from here
            if (auto *badgeHQ = getApp()->getBadgeHQBadges())
            {
                badgeHQ->setWornBadges(userId, self->badgeHQStaffSelected_,
                                       self->badgeHQSelected_);
            }
        })
        .onError([self](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            self->actionInFlight_ = false;
            const auto code = result.parseJson().value("error").toString();
            self->setStatus(
                QStringLiteral("Could not change the BadgeHQ badge: %1")
                    .arg(code.isEmpty() ? result.formatError() : code),
                true);
            self->badgeHQLoaded_ = false;
            self->loadBadgeHQBadges(true);
        })
        .execute();
}

void TwitchBadgePickerDialog::selectBadgeHQ(const QString &badgeId)
{
    this->badgeHQSelected_ = badgeId;
    this->putBadgeHQ(
        {{"badge", badgeId.isEmpty() ? QJsonValue(QJsonValue::Null)
                                     : QJsonValue(badgeId)}},
        badgeId.isEmpty()
            ? QStringLiteral("BadgeHQ badge cleared.")
            : QStringLiteral("BadgeHQ badge set to: %1").arg(badgeId));
}

void TwitchBadgePickerDialog::selectBadgeHQStaff(const QString &badgeId)
{
    this->badgeHQStaffSelected_ = badgeId;
    this->putBadgeHQ(
        {{"staff", badgeId.isEmpty() ? QJsonValue(QJsonValue::Null)
                                     : QJsonValue(badgeId)}},
        badgeId.isEmpty()
            ? QStringLiteral("BadgeHQ staff badge cleared.")
            : QStringLiteral("BadgeHQ staff badge set to: %1").arg(badgeId));
}

void TwitchBadgePickerDialog::setBadgeHQAnimated(const QString &badgeId,
                                                 bool on)
{
    this->badgeHQAnimated_.insert(badgeId, on);
    this->putBadgeHQ(
        {{"animated", QJsonObject{{"badge", badgeId}, {"on", on}}}},
        on ? QStringLiteral("BadgeHQ badge %1 is animated now.").arg(badgeId)
           : QStringLiteral("BadgeHQ badge %1 is still now.").arg(badgeId));
}

namespace {

constexpr auto SEVEN_OVERLAY_API = "https://7overlay.com/api/public";

/// A 7Overlay badge image at `size` pixels, with the version digest
QString sevenOverlayImage(const QString &id, const QJsonObject &badge, int size)
{
    const auto images = badge.value("images").toObject();
    const auto format = images.contains("webp") ? QStringLiteral("webp")
                                                : QStringLiteral("png");
    QUrl url(QString::fromLatin1(SEVEN_OVERLAY_API) +
             QStringLiteral("/badges/") + id + QStringLiteral("/image.") +
             format);
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("size"), QString::number(size));
    const auto version = badge.value("image_version").toString();
    if (!version.isEmpty())
    {
        query.addQueryItem(QStringLiteral("v"), version);
    }
    url.setQuery(query);
    return url.toString();
}

}  // namespace

void TwitchBadgePickerDialog::rebuildSevenOverlayBadges()
{
    if (this->sevenOverlayLoading_ || !this->sevenOverlayLoaded_)
    {
        return;
    }

    if (this->sevenOverlayBadges_.isEmpty())
    {
        this->contentLayout_->addWidget(makeEmptyListLabel(
            QStringLiteral("You don't have any 7Overlay badges you can show "
                           "yet. Pro badges are earned on 7overlay.com."),
            this->contentWidget_));
        return;
    }

    this->addBadgeHQSlot(QStringLiteral("7Overlay badge"),
                         QStringLiteral("No 7Overlay badge"),
                         this->sevenOverlayBadges_, this->sevenOverlaySelected_,
                         [this](const QString &id) {
                             this->selectSevenOverlay(id);
                         });
}

void TwitchBadgePickerDialog::loadSevenOverlayBadges(bool force)
{
    if (this->sevenOverlayLoading_ || (this->sevenOverlayLoaded_ && !force))
    {
        return;
    }

    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (account->isAnon())
    {
        this->setStatus(QStringLiteral("Log in with Twitch to pick a 7Overlay "
                                       "badge."),
                        true);
        this->rebuildContent();
        return;
    }

    this->sevenOverlayLoading_ = true;
    this->setStatus("Loading 7Overlay badges...");
    this->rebuildContent();

    const QPointer<TwitchBadgePickerDialog> self = this;
    const auto fail = [self](const NetworkResult &result) {
        if (!self)
        {
            return;
        }
        self->sevenOverlayLoading_ = false;
        self->setStatus(
            result.status() == 404
                ? QStringLiteral("You don't have a 7Overlay account yet.")
                : QStringLiteral("Could not load 7Overlay badges: %1")
                      .arg(result.formatError()),
            true);
        self->rebuildContent();
    };

    // The badges the user owns, then the catalog for their names and art
    NetworkRequest(QString::fromLatin1(SEVEN_OVERLAY_API) +
                   QStringLiteral("/users/") + account->getUserId() +
                   QStringLiteral("/badges"))
        .header("Accept", "application/json")
        .timeout(15000)
        .onSuccess([self, fail](const NetworkResult &userResult) {
            if (!self)
            {
                return;
            }
            const auto user = userResult.parseJson();
            NetworkRequest(QString::fromLatin1(SEVEN_OVERLAY_API) +
                           QStringLiteral("/badges"))
                .header("Accept", "application/json")
                .timeout(15000)
                .onSuccess([self, user](const NetworkResult &result) {
                    if (!self)
                    {
                        return;
                    }
                    QHash<QString, QJsonObject> catalog;
                    const auto catalogList =
                        result.parseJson().value("badges").toArray();
                    for (const auto &value : catalogList)
                    {
                        const auto badge = value.toObject();
                        catalog.insert(badge.value("id").toString(), badge);
                    }

                    self->sevenOverlayBadges_.clear();
                    self->sevenOverlaySelected_.clear();
                    const auto ownedList = user.value("badges").toArray();
                    for (const auto &value : ownedList)
                    {
                        const auto owned = value.toObject();
                        const auto id = owned.value("id").toString();
                        const auto badge = catalog.value(id);
                        // Pro-only badges stay listed while Pro is paused,
                        // but can't be shown
                        if (id.isEmpty() || badge.isEmpty() ||
                            !owned.value("usable").toBool())
                        {
                            continue;
                        }
                        if (owned.value("active").toBool())
                        {
                            self->sevenOverlaySelected_ = id;
                        }
                        self->sevenOverlayBadges_.push_back({
                            .id = id,
                            .setID = id,
                            .title = badge.value("name").toString(id),
                            .description =
                                badge.value("description").toString(),
                            .image1x = sevenOverlayImage(id, badge, 32),
                            .image2x = sevenOverlayImage(id, badge, 64),
                            .image4x = sevenOverlayImage(id, badge, 128),
                        });
                    }
                    self->sevenOverlayLoading_ = false;
                    self->sevenOverlayLoaded_ = true;
                    self->setStatus({});
                    self->rebuildContent();
                })
                .onError(fail)
                .execute();
        })
        .onError(fail)
        .execute();
}

void TwitchBadgePickerDialog::selectSevenOverlay(const QString &badgeId)
{
    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (account->isAnon())
    {
        return;
    }

    this->sevenOverlaySelected_ = badgeId;
    this->actionInFlight_ = true;
    this->rebuildContent();

    // 7Overlay asks Twitch who the token belongs to, so it can only change
    // the user's own badge
    const QPointer<TwitchBadgePickerDialog> self = this;
    const auto userId = account->getUserId();
    NetworkRequest(QString::fromLatin1(SEVEN_OVERLAY_API) +
                       QStringLiteral("/badges/me/active"),
                   NetworkRequestType::Put)
        .header("Authorization", "Bearer " + account->getOAuthToken().toUtf8())
        .header("Client-Id", account->getOAuthClient().toUtf8())
        .header("Accept", "application/json")
        .json(QJsonObject{{"badge_id", badgeId.isEmpty()
                                           ? QJsonValue(QJsonValue::Null)
                                           : QJsonValue(badgeId)}})
        .timeout(15000)
        .onSuccess([self, badgeId, userId](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            self->actionInFlight_ = false;
            self->channel_->addSystemMessage(
                badgeId.isEmpty()
                    ? QStringLiteral("7Overlay badge hidden.")
                    : QStringLiteral("7Overlay badge set to: %1").arg(badgeId));
            self->rebuildContent();
            // The chat shows the pick right away, before the next list
            if (auto *sevenOverlay = getApp()->getSevenOverlayBadges())
            {
                sevenOverlay->setActiveBadge(
                    userId,
                    result.parseJson().value("active_badge").toObject());
            }
        })
        .onError([self](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            self->actionInFlight_ = false;
            QString reason;
            switch (result.status().value_or(0))
            {
                case 401:
                    reason = QStringLiteral("Twitch login not accepted");
                    break;
                case 403:
                    reason = QStringLiteral(
                        "badge not owned, disabled or needs active Pro");
                    break;
                case 429:
                    reason = QStringLiteral(
                        "too many changes, try again in a minute");
                    break;
                default:
                    reason = result.parseJson().value("error").toString();
                    if (reason.isEmpty())
                    {
                        reason = result.formatError();
                    }
            }
            self->setStatus(
                QStringLiteral("Could not change the 7Overlay badge: %1")
                    .arg(reason),
                true);
            self->sevenOverlayLoaded_ = false;
            self->loadSevenOverlayBadges(true);
        })
        .execute();
}

void TwitchBadgePickerDialog::selectSolrino(const QString &badgeId)
{
    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (account->isAnon())
    {
        return;
    }

    // Keep the order and hidden badges, only change the selection. Twitch
    // confirms who this is, so nobody can change someone else's badges.
    const auto &profile = this->solrinoProfile_;
    QJsonObject body{
        {"userId", account->getUserId()},
        {"revision", profile.value("revision")},
        {"layoutSchemaVersion", profile.value("layoutSchemaVersion").toInt(1)},
        {"order", profile.value("order").toArray()},
        {"hidden", profile.value("hidden").toArray()},
        {"selectedBadge", badgeId.isEmpty() ? QJsonValue(QJsonValue::Null)
                                            : QJsonValue(badgeId)},
        {"badgeSelectionExplicit", true},
    };

    const auto previous = this->solrinoSelected_;
    this->solrinoSelected_ = badgeId;
    this->actionInFlight_ = true;
    this->rebuildContent();

    const QPointer<TwitchBadgePickerDialog> self = this;
    NetworkRequest(QString::fromLatin1(SOLRINO_PROFILE_URL),
                   NetworkRequestType::Put)
        .header("Authorization", "OAuth " + account->getOAuthToken().toUtf8())
        .header("Accept", "application/json")
        .json(body)
        .timeout(15000)
        .onSuccess([self, badgeId](const NetworkResult &) {
            if (!self)
            {
                return;
            }
            self->actionInFlight_ = false;
            self->channel_->addSystemMessage(
                badgeId.isEmpty()
                    ? QStringLiteral("Solrino badge cleared.")
                    : QStringLiteral("Solrino badge set to: %1").arg(badgeId));
            // New revision for the next change; badges for the chat.
            self->loadSolrinoBadges(true);
            getApp()->getSolrinoBadges()->load();
        })
        .onError([self, previous](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            self->actionInFlight_ = false;
            self->solrinoSelected_ = previous;
            self->setStatus(
                QStringLiteral("Could not change the Solrino badge: %1")
                    .arg(result.formatError()),
                true);
            // The profile may have changed elsewhere; load it again.
            self->solrinoLoaded_ = false;
            self->loadSolrinoBadges(true);
        })
        .execute();
}

void TwitchBadgePickerDialog::satorinoRequest(
    const std::optional<QJsonObject> &post,
    const std::function<void(const QJsonObject &)> &onData,
    const std::function<void(const QString &)> &onError)
{
    const QPointer<TwitchBadgePickerDialog> self = this;
    auto request =
        NetworkRequest(QUrl(QString::fromLatin1(post ? SATORINO_SET_BADGE_URL
                                                     : SATORINO_ME_URL)),
                       post ? NetworkRequestType::Post
                            : NetworkRequestType::Get)
            .header("Cookie",
                    "__Host-satorino=" + this->satorinoCookie_.toUtf8())
            .header("Accept", "application/json")
            .timeout(15000);
    if (post)
    {
        request = std::move(request)
                      .header("Origin", SATORINO_ORIGIN)
                      .header("X-Satorino", "1")
                      .json(*post);
    }
    std::move(request)
        .onSuccess([self, post, onData, onError](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            const auto obj = result.parseJson();
            if (!post && !obj.contains(QStringLiteral("ownedBadges")))
            {
                onError(QStringLiteral(
                    "Your Satorino login expired. Connect it again."));
                return;
            }
            onData(obj);
        })
        .onError([self, onError](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            if (result.status() == 401 || result.status() == 403)
            {
                onError(QStringLiteral(
                    "Your Satorino login expired. Connect it again."));
                return;
            }
            const auto message = result.parseJson().value("error").toString();
            onError(message.isEmpty() ? result.formatError() : message);
        })
        .execute();
}

void TwitchBadgePickerDialog::loadSatorino(bool force)
{
    if (this->satorinoLoading_ || (this->satorinoLoaded_ && !force))
    {
        return;
    }

    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (!account || account->isAnon())
    {
        this->setStatus(
            QStringLiteral("Log in with Twitch to connect Satorino."), true);
        this->rebuildContent();
        return;
    }

    if (!this->satorinoCookieRead_)
    {
        this->satorinoLoading_ = true;
        this->setStatus(QStringLiteral("Loading Satorino..."));
        this->rebuildContent();
        Credentials::instance().get(
            QString::fromLatin1(SATORINO_CREDENTIAL_PROVIDER),
            account->getUserId(), this, [this](const QString &cookie) {
                this->satorinoCookieRead_ = true;
                this->satorinoCookie_ = cookie;
                this->satorinoLoading_ = false;
                this->setStatus({});
                this->loadSatorino(true);
            });
        return;
    }

    if (this->satorinoCookie_.isEmpty())
    {
        this->rebuildContent();
        return;
    }

    this->satorinoLoading_ = true;
    this->setStatus(QStringLiteral("Loading Satorino badges..."));
    this->rebuildContent();

    const QPointer<TwitchBadgePickerDialog> self = this;
    this->satorinoRequest(
        std::nullopt,
        [self](const QJsonObject &me) {
            if (!self)
            {
                return;
            }
            NetworkRequest(QUrl(QString::fromLatin1(SATORINO_BADGES_FEED_URL)))
                .header("Accept", "application/json")
                .timeout(15000)
                .onSuccess([self, me](const NetworkResult &feedResult) {
                    if (!self)
                    {
                        return;
                    }
                    auto resolveUrl = [](const QString &raw) {
                        if (raw.startsWith(u'/'))
                        {
                            return QString::fromLatin1(SATORINO_ORIGIN) + raw;
                        }
                        return raw;
                    };

                    auto merged = feedResult.parseJson()
                                      .value(QStringLiteral("badges"))
                                      .toObject();
                    QJsonObject cosmetics;
                    if (me.value(QStringLiteral("cosmeticChoices")).isObject())
                    {
                        cosmetics = me.value(QStringLiteral("cosmeticChoices"))
                                        .toObject();
                    }
                    else if (me.value(QStringLiteral("cosmetic")).isObject())
                    {
                        const auto single =
                            me.value(QStringLiteral("cosmetic")).toObject();
                        const auto singleId =
                            single.value(QStringLiteral("id")).toString();
                        if (!singleId.isEmpty())
                        {
                            cosmetics.insert(singleId, single);
                        }
                    }

                    for (auto it = cosmetics.constBegin();
                         it != cosmetics.constEnd(); ++it)
                    {
                        merged.insert(it.key(), it.value());
                    }

                    self->satorinoMe_ = me;
                    self->satorinoCatalogue_ = merged;
                    self->satorinoCosmetics_ = cosmetics;
                    self->satorinoBadgeLimit_ = std::max(
                        1, me.value(QStringLiteral("badgeLimit")).toInt(1));

                    self->satorinoOrder_.clear();
                    self->satorinoQueue_.clear();
                    const auto displayOrder =
                        me.value(QStringLiteral("displayOrder")).toArray();
                    for (const auto &entry : displayOrder)
                    {
                        const auto id = entry.toString();
                        if (id.isEmpty() || !merged.contains(id) ||
                            self->satorinoOrder_.contains(id))
                        {
                            continue;
                        }
                        self->satorinoOrder_.append(id);
                        if (!cosmetics.contains(id))
                        {
                            self->satorinoQueue_.append(id);
                        }
                    }

                    self->satorinoBadges_.clear();
                    QSet<QString> seen;
                    const auto appendOption = [&](const QString &id,
                                                  bool isCosmetic) {
                        if (id.isEmpty() || seen.contains(id) ||
                            !merged.contains(id))
                        {
                            return;
                        }
                        const auto obj = merged.value(id).toObject();
                        const auto img1 = resolveUrl(
                            obj.value(QStringLiteral("image1x")).toString());
                        auto img2 = resolveUrl(
                            obj.value(QStringLiteral("image2x")).toString());
                        auto img3 = resolveUrl(
                            obj.value(QStringLiteral("image3x")).toString());
                        if (img2.isEmpty())
                        {
                            img2 = img1;
                        }
                        if (img3.isEmpty())
                        {
                            img3 = img2;
                        }
                        if (img1.isEmpty())
                        {
                            return;
                        }

                        auto title = obj.value(QStringLiteral("pickerName"))
                                         .toString()
                                         .trimmed();
                        if (title.isEmpty())
                        {
                            title = obj.value(QStringLiteral("name"))
                                        .toString()
                                        .trimmed();
                        }
                        if (title.isEmpty())
                        {
                            title = id;
                        }

                        seen.insert(id);
                        self->satorinoBadges_.push_back({
                            .badge =
                                {
                                    .id = id,
                                    .setID = id,
                                    .title = title,
                                    .image1x = img1,
                                    .image2x = img2,
                                    .image4x = img3,
                                },
                            .cosmetic = isCosmetic,
                        });
                    };

                    const auto owned =
                        me.value(QStringLiteral("ownedBadges")).toArray();
                    for (const auto &entry : owned)
                    {
                        appendOption(entry.toString(), false);
                    }
                    for (auto it = cosmetics.constBegin();
                         it != cosmetics.constEnd(); ++it)
                    {
                        appendOption(it.key(), true);
                    }

                    self->satorinoLoading_ = false;
                    self->satorinoLoaded_ = true;
                    self->setStatus({});
                    self->rebuildContent();
                })
                .onError([self](const NetworkResult &result) {
                    if (!self)
                    {
                        return;
                    }
                    self->satorinoLoading_ = false;
                    self->satorinoLoaded_ = false;
                    self->setStatus(
                        QStringLiteral("Could not load Satorino badges: %1")
                            .arg(result.formatError()),
                        true);
                    self->rebuildContent();
                })
                .execute();
        },
        [self](const QString &error) {
            if (!self)
            {
                return;
            }
            self->satorinoLoading_ = false;
            self->satorinoLoaded_ = false;
            self->setStatus(error, true);
            self->rebuildContent();
        });
}

void TwitchBadgePickerDialog::rebuildSatorino()
{
    const bool connected = !this->satorinoCookie_.isEmpty();

    auto *headerRow = new QWidget(this->contentWidget_);
    auto *header = new QHBoxLayout(headerRow);
    header->setContentsMargins(0, 0, 0, 0);
    auto *texts = new QVBoxLayout();
    texts->setSpacing(0);
    auto *title = new QLabel("Satorino badges", this->contentWidget_);
    title->setObjectName("TwitchBadgePickerSectionLabel");
    texts->addWidget(title);

    QString hintText;
    if (!connected)
    {
        hintText = QStringLiteral(
            "Connect Satorino to choose the badges you wear in chat.");
    }
    else if (this->satorinoLoaded_ && !this->satorinoLoading_)
    {
        int usedRegular = 0;
        for (const auto &id : std::as_const(this->satorinoOrder_))
        {
            if (!this->satorinoCosmetics_.contains(id))
            {
                ++usedRegular;
            }
        }
        hintText = QStringLiteral(
                       "%1 of %2 regular slots used. Click badges to equip or "
                       "remove.")
                       .arg(usedRegular)
                       .arg(this->satorinoBadgeLimit_);
        if (!this->satorinoCosmetics_.isEmpty())
        {
            hintText += QStringLiteral(" Custom badges use no slots.");
        }
    }
    else
    {
        hintText = QStringLiteral("Choose the badges you wear on Satorino.");
    }

    auto *hint = new QLabel(hintText, this->contentWidget_);
    hint->setWordWrap(true);
    texts->addWidget(hint);
    header->addLayout(texts, 1);

    auto *connectButton =
        new QPushButton(connected ? "Disconnect" : "Connect", headerRow);
    connectButton->setCursor(Qt::PointingHandCursor);
    connectButton->setEnabled(!this->satorinoLoading_ &&
                              !this->actionInFlight_);
    QObject::connect(connectButton, &QPushButton::clicked, this,
                     [this, connected] {
                         // Defer: both rebuild content and delete this button.
                         QTimer::singleShot(0, this, [this, connected] {
                             if (connected)
                             {
                                 this->disconnectSatorino();
                             }
                             else
                             {
                                 this->connectSatorino();
                             }
                         });
                     });
    header->addWidget(connectButton, 0, Qt::AlignTop);
    this->contentLayout_->addWidget(headerRow);

    if (!connected || this->satorinoLoading_ || !this->satorinoLoaded_)
    {
        return;
    }

    if (this->satorinoBadges_.isEmpty())
    {
        this->contentLayout_->addWidget(makeEmptyListLabel(
            QStringLiteral("You don't have any Satorino badges yet. Unlock "
                           "them on satorino.satos.cc."),
            this->contentWidget_));
        return;
    }

    const auto needle = this->searchQuery_.trimmed();
    const int gridColumns = this->badgeGridColumns();
    auto *gridWidget = new QWidget(this->contentWidget_);
    auto *grid = new QGridLayout(gridWidget);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(BADGE_GRID_SPACING);

    int row = 0;
    int col = 0;
    const auto next = [&] {
        if (++col >= gridColumns)
        {
            col = 0;
            ++row;
        }
    };

    if (needle.isEmpty())
    {
        auto *noBadgeTile = new NoBadgeTileButton(gridWidget);
        noBadgeTile->setToolTip(QStringLiteral("No Satorino badge"));
        noBadgeTile->setEnabled(!this->actionInFlight_);
        noBadgeTile->setSelected(this->satorinoOrder_.isEmpty());
        QObject::connect(noBadgeTile, &QPushButton::clicked, this, [this] {
            this->selectSatorino({});
        });
        grid->addWidget(noBadgeTile, row, col);
        next();
    }

    int shown = 0;
    for (const auto &option : std::as_const(this->satorinoBadges_))
    {
        if (!badgeMatchesSearch(option.badge, needle))
        {
            continue;
        }

        auto *tile = new BadgeTileButton(option.badge, gridWidget);
        tile->setSelected(this->satorinoOrder_.contains(option.badge.id));
        tile->setEnabled(!this->actionInFlight_);
        QObject::connect(tile, &QPushButton::clicked, this,
                         [this, id = option.badge.id] {
                             this->selectSatorino(id);
                         });
        grid->addWidget(tile, row, col);
        ++shown;
        next();
    }

    if (shown == 0 && !needle.isEmpty())
    {
        this->contentLayout_->addWidget(makeEmptyListLabel(
            QStringLiteral("No matching badges."), this->contentWidget_));
        return;
    }

    this->contentLayout_->addWidget(gridWidget);
}

void TwitchBadgePickerDialog::connectSatorino()
{
    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (!account || account->isAnon())
    {
        this->setStatus(
            QStringLiteral("Log in with Twitch to connect Satorino."), true);
        return;
    }

    const QPointer<TwitchBadgePickerDialog> self = this;
    const auto cookie = this->askForToken(
        QStringLiteral("Satorino"), {}, QString::fromLatin1(SATORINO_SITE_URL),
        QStringLiteral(
            "1. Click \"Open Satorino\" and sign in there with Twitch.\n"
            "2. Open the developer tools (F12) and go to Application (or "
            "Storage), then Cookies, then https://satorino.satos.cc.\n"
            "3. Copy the value of __Host-satorino and paste it below.\n\n"
            "It stays on this device. If your Satorino session expires, "
            "connect it again."),
        QStringLiteral("Value of __Host-satorino"));
    if (!self || !cookie)
    {
        return;
    }

    auto value = *cookie;
    const QString prefix = QStringLiteral("__Host-satorino=");
    if (value.startsWith(prefix))
    {
        value = value.mid(prefix.size());
    }
    this->satorinoCookie_ = value;
    this->satorinoCookieRead_ = true;
    Credentials::instance().set(
        QString::fromLatin1(SATORINO_CREDENTIAL_PROVIDER), account->getUserId(),
        value);
    this->setStatus({});
    this->loadSatorino(true);
}

void TwitchBadgePickerDialog::disconnectSatorino()
{
    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (account && !account->isAnon())
    {
        Credentials::instance().erase(
            QString::fromLatin1(SATORINO_CREDENTIAL_PROVIDER),
            account->getUserId());
    }
    this->satorinoCookie_.clear();
    this->satorinoLoaded_ = false;
    this->satorinoBadges_.clear();
    this->satorinoOrder_.clear();
    this->satorinoQueue_.clear();
    this->satorinoMe_ = {};
    this->satorinoCatalogue_ = {};
    this->satorinoCosmetics_ = {};
    this->setStatus({});
    this->rebuildContent();
}

void TwitchBadgePickerDialog::selectSatorino(const QString &artworkId)
{
    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (this->actionInFlight_ || this->satorinoCookie_.isEmpty() || !account ||
        account->isAnon())
    {
        return;
    }

    const bool multipleCosmetics =
        this->satorinoMe_.value(QStringLiteral("activeCosmetics")).isArray();
    const bool hasManualCosmetics =
        this->satorinoMe_.value(QStringLiteral("manualCosmetics")).isArray();
    QSet<QString> manualCosmetics;
    if (hasManualCosmetics)
    {
        const auto arr =
            this->satorinoMe_.value(QStringLiteral("manualCosmetics"))
                .toArray();
        for (const auto &v : arr)
        {
            manualCosmetics.insert(v.toString());
        }
    }
    const auto badgeGroups =
        this->satorinoMe_.value(QStringLiteral("badgeGroups")).toObject();

    const auto isCosmetic = [this](const QString &id) {
        return this->satorinoCosmetics_.contains(id);
    };
    const auto isRegular = [&](const QString &id) {
        return !isCosmetic(id);
    };
    const auto singleChoice = [&](const QString &key) {
        return isCosmetic(key) &&
               (!multipleCosmetics ||
                (hasManualCosmetics && !manualCosmetics.contains(key)));
    };

    auto nextOrder = this->satorinoOrder_;
    auto nextQueue = this->satorinoQueue_;

    if (artworkId.isEmpty())
    {
        nextOrder.clear();
    }
    else if (nextOrder.contains(artworkId))
    {
        nextOrder.removeAll(artworkId);
    }
    else
    {
        int replace = -1;
        if (isCosmetic(artworkId))
        {
            if (singleChoice(artworkId))
            {
                for (int i = 0; i < nextOrder.size(); ++i)
                {
                    if (singleChoice(nextOrder[i]))
                    {
                        replace = i;
                        break;
                    }
                }
            }
        }
        else
        {
            const auto newGroup = badgeGroups.value(artworkId).toString();
            for (int i = 0; i < nextOrder.size(); ++i)
            {
                const auto &key = nextOrder[i];
                if (isRegular(key) &&
                    (this->satorinoBadgeLimit_ == 1 ||
                     (!newGroup.isEmpty() &&
                      badgeGroups.value(key).toString() == newGroup)))
                {
                    replace = i;
                    break;
                }
            }
        }

        if (replace < 0 && isRegular(artworkId) &&
            nextQueue.size() >= this->satorinoBadgeLimit_ &&
            !nextQueue.isEmpty())
        {
            nextOrder.removeAll(nextQueue.first());
        }
        if (replace < 0)
        {
            nextOrder.append(artworkId);
        }
        else
        {
            nextOrder[replace] = artworkId;
        }
    }

    QStringList filteredQueue;
    for (const auto &key : std::as_const(nextQueue))
    {
        if (nextOrder.contains(key) && !filteredQueue.contains(key))
        {
            filteredQueue.append(key);
        }
    }
    if (!artworkId.isEmpty() && isRegular(artworkId) &&
        nextOrder.contains(artworkId))
    {
        filteredQueue.removeAll(artworkId);
        filteredQueue.append(artworkId);
    }
    nextQueue = std::move(filteredQueue);

    QJsonArray badgeIds;
    QJsonArray displayOrder;
    QJsonArray worn;
    for (const auto &id : std::as_const(nextOrder))
    {
        displayOrder.append(id);
        if (isCosmetic(id))
        {
            worn.append(id);
        }
        else
        {
            badgeIds.append(id);
        }
    }

    QJsonObject selection{
        {QStringLiteral("badgeIds"), badgeIds},
        {QStringLiteral("displayOrder"), displayOrder},
    };
    if (multipleCosmetics)
    {
        selection.insert(QStringLiteral("cosmeticIds"), worn);
    }
    else if (this->satorinoMe_.value(QStringLiteral("cosmeticChoices"))
                 .isObject())
    {
        selection.insert(QStringLiteral("cosmeticId"),
                         worn.isEmpty() ? QJsonValue(QJsonValue::Null)
                                        : worn.first());
    }
    else if (this->satorinoMe_.value(QStringLiteral("cosmetic")).isObject())
    {
        selection.insert(QStringLiteral("showCosmetic"), !worn.isEmpty());
    }

    this->actionInFlight_ = true;
    this->setStatus({});
    this->rebuildContent();

    const QPointer<TwitchBadgePickerDialog> self = this;
    const auto userId = account->getUserId();
    this->satorinoRequest(
        selection,
        [self, userId, nextOrder, nextQueue](const QJsonObject &) {
            if (!self)
            {
                return;
            }
            self->actionInFlight_ = false;
            self->satorinoOrder_ = nextOrder;
            self->satorinoQueue_ = nextQueue;

            if (auto *provider = getApp()->getSatorinoBadges())
            {
                std::vector<EmotePtr> emotes;
                emotes.reserve(static_cast<std::size_t>(nextOrder.size()));
                for (const auto &id : std::as_const(nextOrder))
                {
                    if (auto emote = SatorinoBadges::makeBadgeFromJson(
                            id, self->satorinoCatalogue_.value(id).toObject()))
                    {
                        emotes.push_back(std::move(emote));
                    }
                }
                provider->setUserBadges(userId, std::move(emotes));
                provider->reload();
            }

            if (self->channel_ != nullptr)
            {
                self->channel_->addSystemMessage(
                    nextOrder.isEmpty()
                        ? QStringLiteral("Satorino badges hidden.")
                        : QStringLiteral("Satorino badges updated."));
            }
            self->rebuildContent();
        },
        [self](const QString &error) {
            if (!self)
            {
                return;
            }
            self->actionInFlight_ = false;
            self->setStatus(
                QStringLiteral("Could not change Satorino badges: %1")
                    .arg(error),
                true);
            self->rebuildContent();
        });
}

namespace {

QString pickBetterinoImageUrl(const QJsonObject &obj)
{
    for (const QStringView key : {
             u"animated_url",
             u"url",
             u"image_url",
             u"base_image_url",
         })
    {
        const auto candidate = obj.value(key).toString().trimmed();
        if (!candidate.isEmpty())
        {
            return candidate;
        }
    }
    return {};
}

GqlBadge makeBetterinoGqlBadge(const QString &id, const QString &title,
                               const QString &url,
                               const QString &description = {})
{
    return GqlBadge{
        .id = id,
        .setID = id,
        .title = title,
        .description = description,
        .image1x = url,
        .image2x = url,
        .image4x = url,
    };
}

QString sanitizeBetterinoSessionId(const QString &raw)
{
    auto sid = raw.trimmed();
    if (sid.startsWith(QStringLiteral("PHPSESSID="), Qt::CaseInsensitive))
    {
        sid = sid.mid(10).trimmed();
    }
    const auto semi = sid.indexOf(u';');
    if (semi >= 0)
    {
        sid = sid.left(semi).trimmed();
    }
    if (sid.size() >= 2 &&
        ((sid.front() == u'"' && sid.back() == u'"') ||
         (sid.front() == u'\'' && sid.back() == u'\'')))
    {
        sid = sid.mid(1, sid.size() - 2).trimmed();
    }
    return sid;
}

bool betterinoSelectionConfirmed(const QJsonObject &requestBody,
                                 const QString &resType,
                                 const QJsonObject &selected)
{
    const auto wantType =
        requestBody.value(QStringLiteral("selected_type")).toString();
    if (resType != wantType)
    {
        return false;
    }
    if (wantType == QStringLiteral("none"))
    {
        return selected.isEmpty();
    }
    if (selected.isEmpty())
    {
        return false;
    }

    int gotId = 0;
    if (wantType == QStringLiteral("user_badge"))
    {
        gotId = selected.value(QStringLiteral("user_badge_id"))
                    .toInt(selected.value(QStringLiteral("id")).toInt());
    }
    else if (wantType == QStringLiteral("collector_badge"))
    {
        gotId = selected.value(QStringLiteral("collection_tier_id"))
                    .toInt(selected.value(QStringLiteral("id")).toInt());
    }
    else
    {
        gotId = selected.value(QStringLiteral("id")).toInt();
    }
    if (gotId != requestBody.value(QStringLiteral("id")).toInt())
    {
        return false;
    }

    if (requestBody.contains(QStringLiteral("tomoe_level")))
    {
        const int gotLevel =
            selected.value(QStringLiteral("display_tomoe_level"))
                .toInt(selected.value(QStringLiteral("tomoe_level")).toInt());
        if (gotLevel != requestBody.value(QStringLiteral("tomoe_level")).toInt())
        {
            return false;
        }
    }

    if (requestBody.value(QStringLiteral("t6")).toBool() !=
        selected.value(QStringLiteral("display_t6")).toBool())
    {
        return false;
    }

    const int wantFrame =
        std::max(0, requestBody.value(QStringLiteral("frame_id")).toInt());
    int gotFrame = selected.value(QStringLiteral("frame_id")).toInt();
    if (gotFrame <= 0 && selected.value(QStringLiteral("frame")).isObject())
    {
        gotFrame = selected.value(QStringLiteral("frame"))
                       .toObject()
                       .value(QStringLiteral("id"))
                       .toInt();
    }
    gotFrame = std::max(0, gotFrame);
    return gotFrame == wantFrame;
}

}  // namespace

void TwitchBadgePickerDialog::applyBetterinoSelected(
    const QJsonObject &selectedObj)
{
    if (selectedObj.isEmpty())
    {
        this->betterinoSelectedType_ = QStringLiteral("none");
        this->betterinoSelectedId_ = 0;
        this->betterinoSelectedTomoe_ = 0;
        this->betterinoSelectedT6_ = false;
        this->betterinoSelectedFrameId_ = 0;
        return;
    }

    const auto type =
        selectedObj.value(QStringLiteral("selected_type")).toString().trimmed();
    if (type.isEmpty() || type == QStringLiteral("none"))
    {
        this->betterinoSelectedType_ = QStringLiteral("none");
        this->betterinoSelectedId_ = 0;
        this->betterinoSelectedTomoe_ = 0;
        this->betterinoSelectedT6_ = false;
        this->betterinoSelectedFrameId_ = 0;
        return;
    }

    this->betterinoSelectedType_ = type;
    int id = 0;
    if (type == QStringLiteral("user_badge"))
    {
        id = selectedObj.value(QStringLiteral("user_badge_id"))
                 .toInt(selectedObj.value(QStringLiteral("id")).toInt());
    }
    else if (type == QStringLiteral("collector_badge"))
    {
        id = selectedObj.value(QStringLiteral("collection_tier_id"))
                 .toInt(selectedObj.value(QStringLiteral("id")).toInt());
    }
    else
    {
        id = selectedObj.value(QStringLiteral("id")).toInt();
    }
    this->betterinoSelectedId_ = id;
    this->betterinoSelectedTomoe_ =
        selectedObj.value(QStringLiteral("display_tomoe_level"))
            .toInt(selectedObj.value(QStringLiteral("tomoe_level")).toInt());
    this->betterinoSelectedT6_ =
        selectedObj.value(QStringLiteral("display_t6")).toBool();
    int frameId = selectedObj.value(QStringLiteral("frame_id")).toInt();
    if (frameId <= 0 && selectedObj.value(QStringLiteral("frame")).isObject())
    {
        frameId = selectedObj.value(QStringLiteral("frame"))
                      .toObject()
                      .value(QStringLiteral("id"))
                      .toInt();
    }
    this->betterinoSelectedFrameId_ = frameId > 0 ? frameId : 0;
}

void TwitchBadgePickerDialog::applyBetterinoUserData(
    const QJsonObject &data, const QString &twitchUserId, bool preserveStatus)
{
    const auto userObj = data.value(QStringLiteral("user")).toObject();
    if (userObj.contains(QStringLiteral("can_wear_all")))
    {
        this->betterinoCanWearAll_ =
            userObj.value(QStringLiteral("can_wear_all")).toBool();
    }

    const auto selectedBadge =
        data.value(QStringLiteral("selected_badge")).toObject();
    this->applyBetterinoSelected(selectedBadge);
    if (auto *provider = getApp()->getBetterinoBadges())
    {
        if (selectedBadge.isEmpty())
        {
            provider->setUserBadge(twitchUserId, std::nullopt);
        }
        else if (auto parsed =
                     BetterinoBadges::parseSelectedBadge(selectedBadge))
        {
            provider->setUserBadge(twitchUserId, std::move(parsed));
        }
    }

    this->betterinoBadges_.clear();
    const auto badgesArr = data.value(QStringLiteral("badges")).toArray();
    for (const auto &value : badgesArr)
    {
        if (!value.isObject())
        {
            continue;
        }
        const auto obj = value.toObject();
        const int id = obj.value(QStringLiteral("user_badge_id"))
                           .toInt(obj.value(QStringLiteral("id")).toInt());
        if (id <= 0)
        {
            continue;
        }
        auto name = obj.value(QStringLiteral("name")).toString().trimmed();
        if (name.isEmpty())
        {
            name =
                obj.value(QStringLiteral("variant_name")).toString().trimmed();
        }
        if (name.isEmpty())
        {
            name =
                obj.value(QStringLiteral("variant_slug")).toString().trimmed();
        }
        if (name.isEmpty())
        {
            name = QStringLiteral("Badge %1").arg(id);
        }

        const int ownedTomoe =
            obj.value(QStringLiteral("owned_tomoe_level"))
                .toInt(obj.value(QStringLiteral("tomoe_level")).toInt());
        const bool t6Unlocked =
            obj.value(QStringLiteral("t6_unlocked")).toBool();
        const bool wearAlways =
            obj.value(QStringLiteral("wear_policy")).toString().trimmed() ==
            QStringLiteral("always");
        const auto badgeUrl = pickBetterinoImageUrl(obj);
        if (badgeUrl.isEmpty())
        {
            continue;
        }

        QVector<BetterinoTomoeOption> tomoeLevels;
        const auto tomoeArr =
            obj.value(QStringLiteral("tomoe_levels")).toArray();
        for (const auto &tVal : tomoeArr)
        {
            if (!tVal.isObject())
            {
                continue;
            }
            const auto tObj = tVal.toObject();
            const int level =
                tObj.value(QStringLiteral("level"))
                    .toInt(tObj.value(QStringLiteral("tomoe_level")).toInt());
            const bool unlocked =
                tObj.contains(QStringLiteral("unlocked"))
                    ? tObj.value(QStringLiteral("unlocked")).toBool()
                    : (level <= ownedTomoe);
            if (!unlocked)
            {
                continue;
            }
            const auto tUrl = pickBetterinoImageUrl(tObj);
            if (tUrl.isEmpty())
            {
                continue;
            }
            auto tLabel =
                tObj.value(QStringLiteral("label")).toString().trimmed();
            if (tLabel.isEmpty())
            {
                tLabel =
                    tObj.value(QStringLiteral("name")).toString().trimmed();
            }
            if (tLabel.isEmpty())
            {
                tLabel = QStringLiteral("Tomoe %1").arg(level);
            }
            tomoeLevels.push_back({
                .level = level,
                .badge = makeBetterinoGqlBadge(
                    QStringLiteral("%1:t%2").arg(id).arg(level), tLabel, tUrl),
                .spinUrl = tObj.value(QStringLiteral("t6_image_url"))
                               .toString()
                               .trimmed(),
                .t6Unlocked =
                    tObj.value(QStringLiteral("t6_unlocked")).toBool(),
            });
        }
        std::ranges::sort(tomoeLevels, [](const auto &a, const auto &b) {
            return a.level < b.level;
        });

        this->betterinoBadges_.push_back({
            .id = id,
            .name = name,
            .ownedTomoeLevel = ownedTomoe,
            .t6Unlocked = t6Unlocked,
            .wearAlways = wearAlways,
            .badge =
                makeBetterinoGqlBadge(QString::number(id), name, badgeUrl),
            .tomoeLevels = std::move(tomoeLevels),
        });
    }

    this->betterinoCollectors_.clear();
    const auto collectorsArr =
        data.value(QStringLiteral("unlocked_collector_badges")).toArray();
    for (const auto &value : collectorsArr)
    {
        if (!value.isObject())
        {
            continue;
        }
        const auto obj = value.toObject();
        const int id = obj.value(QStringLiteral("id")).toInt();
        const auto url = pickBetterinoImageUrl(obj);
        if (id <= 0 || url.isEmpty())
        {
            continue;
        }
        const auto name = obj.value(QStringLiteral("name"))
                              .toString(QStringLiteral("Collector %1").arg(id))
                              .trimmed();
        this->betterinoCollectors_.push_back({
            .id = id,
            .badge = makeBetterinoGqlBadge(
                QStringLiteral("collector:%1").arg(id), name, url),
        });
    }

    this->betterinoFrames_.clear();
    const auto framesArr =
        data.value(QStringLiteral("unlocked_frames")).toArray();
    for (const auto &value : framesArr)
    {
        if (!value.isObject())
        {
            continue;
        }
        const auto obj = value.toObject();
        const int id = obj.value(QStringLiteral("id")).toInt();
        const auto url = pickBetterinoImageUrl(obj);
        if (id <= 0 || url.isEmpty())
        {
            continue;
        }
        const auto name = obj.value(QStringLiteral("name"))
                              .toString(QStringLiteral("Frame %1").arg(id))
                              .trimmed();
        this->betterinoFrames_.push_back({
            .id = id,
            .badge = makeBetterinoGqlBadge(QStringLiteral("frame:%1").arg(id),
                                           name, url),
        });
    }

    this->betterinoNoAccount_ = false;
    this->betterinoLoading_ = false;
    this->betterinoLoaded_ = true;
    if (!preserveStatus)
    {
        this->setStatus({});
    }
    this->rebuildContent();
    this->updatePreview();
}

void TwitchBadgePickerDialog::fetchBetterinoPublicUser(
    const QString &twitchUserId, bool preserveStatus)
{
    const QPointer<TwitchBadgePickerDialog> self = this;
    const auto userUrl = QString::fromLatin1(BETTERINO_API_BASE) +
                         QStringLiteral("/user/") + twitchUserId;

    auto req = NetworkRequest(QUrl(userUrl))
                   .header("Accept", "application/json")
                   .timeout(15000);
    if (!this->betterinoCredential_.isEmpty() &&
        !this->betterinoCredential_.startsWith(BETTERINO_COOKIE_PREFIX))
    {
        req = std::move(req).header("X-Betterino-Token",
                                    this->betterinoCredential_.toUtf8());
    }

    std::move(req)
        .onSuccess([self, twitchUserId,
                    preserveStatus](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            const auto root = result.parseJson();
            const auto data = root.value(QStringLiteral("data")).toObject();
            self->applyBetterinoUserData(data, twitchUserId, preserveStatus);
        })
        .onError([self, preserveStatus](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            self->betterinoLoading_ = false;
            if (result.status() == 404)
            {
                self->betterinoNoAccount_ = true;
                self->betterinoLoaded_ = true;
                self->betterinoBadges_.clear();
                self->betterinoCollectors_.clear();
                self->betterinoFrames_.clear();
                self->applyBetterinoSelected({});
                if (!preserveStatus)
                {
                    self->setStatus({});
                }
                self->rebuildContent();
                return;
            }
            if (!preserveStatus)
            {
                self->setStatus(
                    QStringLiteral("Could not load Betterino badges: %1")
                        .arg(result.formatError()),
                    true);
                self->rebuildContent();
            }
        })
        .execute();
}

namespace {

QString sanitizeCookieValue(const QString &raw, const QString &cookieName)
{
    auto val = raw.trimmed();
    const auto prefix = cookieName + u'=';
    if (val.startsWith(prefix, Qt::CaseInsensitive))
    {
        val = val.mid(prefix.size()).trimmed();
    }
    const auto semi = val.indexOf(u';');
    if (semi >= 0)
    {
        val = val.left(semi).trimmed();
    }
    if (val.size() >= 2 &&
        ((val.front() == u'"' && val.back() == u'"') ||
         (val.front() == u'\'' && val.back() == u'\'')))
    {
        val = val.mid(1, val.size() - 2).trimmed();
    }
    return val;
}

GqlBadge makeSimpleGqlBadge(const QString &id, const QString &title,
                            const QString &img1, const QString &img2 = {},
                            const QString &img4 = {})
{
    const auto resolved2 = img2.isEmpty() ? img1 : img2;
    const auto resolved4 = img4.isEmpty() ? resolved2 : img4;
    return GqlBadge{
        .id = id,
        .setID = id,
        .title = title,
        .image1x = img1,
        .image2x = resolved2,
        .image4x = resolved4,
    };
}

QString parseModdexCookie(const QString &raw)
{
    auto value = raw.trimmed();
    if (value.isEmpty() || value.contains(u'\n') || value.contains(u'\r'))
    {
        return {};
    }
    auto stripMatchingQuotes = [](QString &s) {
        while (s.size() >= 2 &&
               ((s.front() == u'"' && s.back() == u'"') ||
                (s.front() == u'\'' && s.back() == u'\'')))
        {
            s = s.mid(1, s.size() - 2).trimmed();
        }
    };
    stripMatchingQuotes(value);
    if (value.startsWith(QStringLiteral("Cookie:"), Qt::CaseInsensitive))
    {
        value = value.mid(7).trimmed();
    }
    const auto cookieName = QString::fromLatin1(MODDEX_SESSION_COOKIE);
    const auto idx = value.indexOf(cookieName + u'=', 0, Qt::CaseInsensitive);
    if (idx >= 0)
    {
        return sanitizeCookieValue(value.mid(idx), cookieName);
    }
    stripMatchingQuotes(value);
    return value;
}

QString extractJsonObjectAt(const QString &text, qsizetype startBrace)
{
    if (startBrace < 0 || startBrace >= text.size() || text[startBrace] != u'{')
    {
        return {};
    }
    int depth = 0;
    bool inString = false;
    bool escaped = false;
    for (qsizetype i = startBrace; i < text.size(); ++i)
    {
        const QChar c = text[i];
        if (inString)
        {
            if (escaped)
            {
                escaped = false;
            }
            else if (c == u'\\')
            {
                escaped = true;
            }
            else if (c == u'"')
            {
                inString = false;
            }
            continue;
        }
        if (c == u'"')
        {
            inString = true;
        }
        else if (c == u'{')
        {
            ++depth;
        }
        else if (c == u'}')
        {
            --depth;
            if (depth == 0)
            {
                return text.mid(startBrace, i - startBrace + 1);
            }
        }
    }
    return {};
}

QString findModdexActionId(const QString &js, const QString &actionName)
{
    const auto marker = QStringLiteral("\"%1\"").arg(actionName);
    qsizetype pos = js.indexOf(marker);
    while (pos >= 0)
    {
        const auto refPos =
            js.lastIndexOf(QStringLiteral("createServerReference"), pos);
        if (refPos >= 0 && pos - refPos < 250)
        {
            const auto firstQuote = js.indexOf(u'"', refPos);
            if (firstQuote > refPos && firstQuote < pos)
            {
                const auto secondQuote = js.indexOf(u'"', firstQuote + 1);
                if (secondQuote > firstQuote && secondQuote < pos)
                {
                    const auto candidate =
                        js.mid(firstQuote + 1, secondQuote - firstQuote - 1);
                    if (candidate.size() >= 40)
                    {
                        bool hexOk = true;
                        for (const QChar ch : candidate)
                        {
                            const bool isHex =
                                (ch >= u'0' && ch <= u'9') ||
                                (ch >= u'a' && ch <= u'f') ||
                                (ch >= u'A' && ch <= u'F');
                            if (!isHex)
                            {
                                hexOk = false;
                                break;
                            }
                        }
                        if (hexOk)
                        {
                            return candidate;
                        }
                    }
                }
            }
        }
        pos = js.indexOf(marker, pos + marker.size());
    }
    return {};
}

QString moddexBadgeImageUrl(const QString &slug, bool animated, int scale)
{
    const auto folder = animated ? slug + QStringLiteral("-animated") : slug;
    return QStringLiteral("https://moddex.tv/badges/%1/%2x.webp")
        .arg(folder)
        .arg(scale);
}

}  // namespace

void TwitchBadgePickerDialog::connectModdex()
{
    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (!account || account->isAnon())
    {
        this->setStatus(QStringLiteral("Log in with Twitch to connect Moddex."),
                        true);
        this->rebuildContent();
        return;
    }

    const QPointer<TwitchBadgePickerDialog> self = this;
    const auto pasted = this->askForToken(
        QStringLiteral("Moddex"), {}, QString::fromLatin1(MODDEX_SITE_URL),
        QStringLiteral(
            "1. Click \"Open Moddex\" (opens moddex.tv/support) and sign in "
            "with Twitch.\n"
            "2. Press F12 -> Storage / Application -> Cookies -> "
            "https://moddex.tv.\n"
            "3. Copy the value of \"__Secure-authjs.session-token\" and paste "
            "it below.\n\n"
            "It stays on this device."),
        QStringLiteral("Value of __Secure-authjs.session-token"));
    if (!self || !pasted)
    {
        return;
    }

    const auto cookie = parseModdexCookie(*pasted);
    if (cookie.isEmpty())
    {
        this->setStatus(
            QStringLiteral("Paste a valid Moddex session cookie."), true);
        this->rebuildContent();
        return;
    }

    const auto userId = account->getUserId();
    this->moddexLoading_ = true;
    this->setStatus(QStringLiteral("Verifying Moddex login..."));
    this->rebuildContent();

    NetworkRequest(QUrl(QString::fromLatin1(MODDEX_SESSION_URL)),
                   NetworkRequestType::Get)
        .header("Cookie",
                QByteArray(MODDEX_SESSION_COOKIE) + "=" + cookie.toUtf8())
        .header("Accept", "application/json")
        .attribute(QNetworkRequest::CookieLoadControlAttribute,
                   QNetworkRequest::Manual)
        .attribute(QNetworkRequest::CookieSaveControlAttribute,
                   QNetworkRequest::Manual)
        .timeout(15000)
        .onSuccess([self, userId, cookie](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            const auto root = result.parseJson();
            if (!root.value(QStringLiteral("user")).isObject())
            {
                self->moddexLoading_ = false;
                if (self->view_ == View::Moddex)
                {
                    self->setStatus(
                        QStringLiteral(
                            "Could not connect Moddex: Invalid or expired "
                            "__Secure-authjs.session-token cookie."),
                        true);
                    self->rebuildContent();
                }
                return;
            }
            self->moddexLoading_ = false;
            self->moddexCookie_ = cookie;
            self->moddexCookieRead_ = true;
            self->moddexLoaded_ = false;
            Credentials::instance().set(
                QString::fromLatin1(MODDEX_CREDENTIAL_PROVIDER), userId,
                cookie);
            if (self->view_ == View::Moddex)
            {
                self->setStatus({});
            }
            self->loadModdex(true);
        })
        .onError([self](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            self->moddexLoading_ = false;
            if (self->view_ == View::Moddex)
            {
                self->setStatus(QStringLiteral("Could not connect Moddex: %1")
                                    .arg(result.formatError()),
                                true);
                self->rebuildContent();
            }
        })
        .execute();
}

void TwitchBadgePickerDialog::disconnectModdex()
{
    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (account && !account->isAnon())
    {
        Credentials::instance().erase(
            QString::fromLatin1(MODDEX_CREDENTIAL_PROVIDER),
            account->getUserId());
    }
    this->moddexCookie_.clear();
    this->moddexLoaded_ = false;
    this->moddexBadges_.clear();
    this->moddexSelected_.clear();
    this->moddexPatron_ = false;
    this->moddexAnimate_ = true;
    this->setStatus({});
    this->rebuildContent();
}

void TwitchBadgePickerDialog::loadModdex(bool force)
{
    if (this->moddexLoading_ || (this->moddexLoaded_ && !force))
    {
        return;
    }

    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (!account || account->isAnon())
    {
        this->setStatus(QStringLiteral("Log in with Twitch to connect Moddex."),
                        true);
        this->rebuildContent();
        return;
    }

    if (!this->moddexCookieRead_)
    {
        this->moddexLoading_ = true;
        this->setStatus(QStringLiteral("Loading Moddex..."));
        this->rebuildContent();
        const QPointer<TwitchBadgePickerDialog> self = this;
        Credentials::instance().get(
            QString::fromLatin1(MODDEX_CREDENTIAL_PROVIDER),
            account->getUserId(), this, [self](const QString &cookie) {
                if (!self)
                {
                    return;
                }
                self->moddexCookieRead_ = true;
                self->moddexCookie_ = cookie;
                self->moddexLoading_ = false;
                if (self->view_ == View::Moddex)
                {
                    self->setStatus({});
                }
                self->loadModdex(true);
            });
        return;
    }

    if (this->moddexCookie_.isEmpty())
    {
        this->rebuildContent();
        return;
    }

    const auto userId = account->getUserId();
    this->moddexLoading_ = true;
    this->setStatus(QStringLiteral("Loading Moddex badges..."));
    this->rebuildContent();

    const QPointer<TwitchBadgePickerDialog> self = this;
    NetworkRequest(QUrl(QString::fromLatin1(MODDEX_RSC_URL)),
                   NetworkRequestType::Get)
        .header("RSC", "1")
        .header("Cookie", QByteArray(MODDEX_SESSION_COOKIE) + "=" +
                              this->moddexCookie_.toUtf8())
        .header("Accept", "*/*")
        .attribute(QNetworkRequest::CookieLoadControlAttribute,
                   QNetworkRequest::Manual)
        .attribute(QNetworkRequest::CookieSaveControlAttribute,
                   QNetworkRequest::Manual)
        .followRedirects(true)
        .timeout(15000)
        .onSuccess([self, userId](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            const auto body = QString::fromUtf8(result.getData());
            const auto markerPos =
                body.indexOf(QStringLiteral("\"view\":\"support\""));
            QJsonObject propsObj;
            if (markerPos >= 0)
            {
                const auto braceStart = body.lastIndexOf(u'{', markerPos);
                const auto jsonStr = extractJsonObjectAt(body, braceStart);
                const auto doc = QJsonDocument::fromJson(jsonStr.toUtf8());
                if (doc.isObject())
                {
                    propsObj = doc.object();
                }
            }
            if (propsObj.isEmpty())
            {
                self->moddexLoading_ = false;
                self->moddexLoaded_ = false;
                if (self->view_ == View::Moddex)
                {
                    self->setStatus(
                        QStringLiteral("Could not load Moddex badges: "
                                       "Unexpected response from moddex.tv."),
                        true);
                    self->rebuildContent();
                }
                return;
            }

            const auto meVal = propsObj.value(QStringLiteral("me"));
            if (!meVal.isObject())
            {
                self->moddexLoading_ = false;
                self->moddexLoaded_ = false;
                if (self->view_ == View::Moddex)
                {
                    self->setStatus(
                        QStringLiteral("Could not load Moddex badges: Your "
                                       "Moddex login expired. Connect it "
                                       "again."),
                        true);
                    self->rebuildContent();
                }
                return;
            }

            const auto me = meVal.toObject();
            const auto patronVia =
                me.value(QStringLiteral("patronVia")).toString();
            const auto patronUntil =
                me.value(QStringLiteral("patronUntil")).toString();
            bool isPatron = patronVia == QStringLiteral("admin");
            if (!isPatron && !patronUntil.isEmpty())
            {
                const auto dt =
                    QDateTime::fromString(patronUntil, Qt::ISODateWithMs);
                if (dt.isValid() && dt > QDateTime::currentDateTimeUtc())
                {
                    isPatron = true;
                }
                else
                {
                    const auto dt2 =
                        QDateTime::fromString(patronUntil, Qt::ISODate);
                    isPatron =
                        dt2.isValid() && dt2 > QDateTime::currentDateTimeUtc();
                }
            }

            self->moddexPatron_ = isPatron;
            self->moddexAnimate_ =
                me.value(QStringLiteral("animate")).toBool(true);
            self->moddexSelected_ =
                me.value(QStringLiteral("selected")).toString().trimmed();
            self->moddexBadges_.clear();

            const bool anim = self->moddexPatron_ && self->moddexAnimate_;
            QString selectedName;
            for (const auto &val :
                 me.value(QStringLiteral("wearable")).toArray())
            {
                if (!val.isObject())
                {
                    continue;
                }
                const auto obj = val.toObject();
                const auto slug =
                    obj.value(QStringLiteral("slug")).toString().trimmed();
                if (slug.isEmpty())
                {
                    continue;
                }
                auto name = obj.value(QStringLiteral("name")).toString().trimmed();
                if (name.isEmpty())
                {
                    name = slug;
                }
                if (slug == self->moddexSelected_)
                {
                    selectedName = name;
                }
                const bool design =
                    obj.value(QStringLiteral("design")).toBool(false);
                self->moddexBadges_.push_back({
                    .slug = slug,
                    .name = name,
                    .design = design,
                    .badge = makeSimpleGqlBadge(
                        slug, name, moddexBadgeImageUrl(slug, anim, 1),
                        moddexBadgeImageUrl(slug, anim, 2),
                        moddexBadgeImageUrl(slug, anim, 4)),
                });
            }

            if (auto *provider = getApp()->getModdexBadges())
            {
                provider->setUserBadge(
                    userId, self->moddexSelected_,
                    self->moddexSelected_.isEmpty()
                        ? nullptr
                        : ModdexBadges::makeBadgeFromSlug(
                              self->moddexSelected_, selectedName, anim));
            }

            self->moddexLoading_ = false;
            self->moddexLoaded_ = true;
            if (self->view_ == View::Moddex)
            {
                self->setStatus({});
                self->rebuildContent();
                self->updatePreview();
            }
        })
        .onError([self](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            self->moddexLoading_ = false;
            self->moddexLoaded_ = false;
            if (self->view_ == View::Moddex)
            {
                self->setStatus(QStringLiteral("Could not load Moddex badges: %1")
                                    .arg(result.formatError()),
                                true);
                self->rebuildContent();
            }
        })
        .execute();
}

void TwitchBadgePickerDialog::discoverModdexActionIds(
    const std::function<void(bool ok)> &onDone)
{
    const QPointer<TwitchBadgePickerDialog> self = this;
    NetworkRequest(QUrl(QString::fromLatin1(MODDEX_SITE_URL)),
                   NetworkRequestType::Get)
        .header("Accept", "text/html")
        .followRedirects(true)
        .timeout(15000)
        .onSuccess([self, onDone](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            const auto html = QString::fromUtf8(result.getData());
            QStringList chunkUrls;
            const auto prefix = QStringLiteral("/_next/static/chunks/");
            qsizetype pos = html.indexOf(prefix);
            while (pos >= 0)
            {
                qsizetype end = pos;
                while (end < html.size() && html[end] != u'"' &&
                       html[end] != u'\'' && html[end] != u'\\' &&
                       !html[end].isSpace())
                {
                    ++end;
                }
                const auto rel = html.mid(pos, end - pos);
                if (rel.contains(QStringLiteral(".js")) &&
                    !chunkUrls.contains(rel))
                {
                    chunkUrls.append(rel);
                }
                pos = html.indexOf(prefix, end);
            }
            if (chunkUrls.isEmpty())
            {
                onDone(false);
                return;
            }
            auto remaining = std::make_shared<int>(chunkUrls.size());
            auto finished = std::make_shared<bool>(false);
            for (const auto &rel : std::as_const(chunkUrls))
            {
                NetworkRequest(QUrl(QString::fromLatin1(MODDEX_ORIGIN) + rel),
                               NetworkRequestType::Get)
                    .timeout(10000)
                    .onSuccess([self, remaining, finished,
                                onDone](const NetworkResult &chunkRes) {
                        if (!self || *finished)
                        {
                            return;
                        }
                        const auto js = QString::fromUtf8(chunkRes.getData());
                        const auto sel = findModdexActionId(
                            js, QStringLiteral("setSelectedUserChatBadge"));
                        if (!sel.isEmpty())
                        {
                            self->moddexSelectActionId_ = sel;
                        }
                        const auto anim = findModdexActionId(
                            js, QStringLiteral("setChatBadgeAnimate"));
                        if (!anim.isEmpty())
                        {
                            self->moddexAnimateActionId_ = anim;
                        }
                        if (!self->moddexSelectActionId_.isEmpty() &&
                            !self->moddexAnimateActionId_.isEmpty())
                        {
                            *finished = true;
                            onDone(true);
                            return;
                        }
                        if (--(*remaining) == 0 && !*finished)
                        {
                            *finished = true;
                            onDone(!self->moddexSelectActionId_.isEmpty());
                        }
                    })
                    .onError([remaining, finished, onDone](const NetworkResult &) {
                        if (!*finished && --(*remaining) == 0)
                        {
                            *finished = true;
                            onDone(false);
                        }
                    })
                    .execute();
            }
        })
        .onError([onDone](const NetworkResult &) {
            onDone(false);
        })
        .execute();
}

void TwitchBadgePickerDialog::moddexServerAction(
    const QString &actionId, const QString &argJson, bool isAnimateAction,
    bool allowRediscover,
    const std::function<void(const QJsonObject &result)> &onSuccess,
    const std::function<void(const QString &error)> &onError)
{
    const QPointer<TwitchBadgePickerDialog> self = this;
    const auto parseActionReply =
        [](const QByteArray &raw) -> std::optional<QJsonObject> {
        const auto lines = QString::fromUtf8(raw).split(u'\n');
        for (const auto &line : lines)
        {
            if (line.startsWith(QStringLiteral("1:")))
            {
                const auto doc = QJsonDocument::fromJson(line.mid(2).toUtf8());
                if (doc.isObject())
                {
                    return doc.object();
                }
            }
        }
        return std::nullopt;
    };

    NetworkRequest(QUrl(QString::fromLatin1(MODDEX_SITE_URL)),
                   NetworkRequestType::Post)
        .payload(argJson.toUtf8())
        .header(QNetworkRequest::ContentTypeHeader,
                "text/plain;charset=UTF-8")
        .header("Accept", "text/x-component")
        .header("Next-Action", actionId.toUtf8())
        .header("Origin", MODDEX_ORIGIN)
        .header("Cookie", QByteArray(MODDEX_SESSION_COOKIE) + "=" +
                              this->moddexCookie_.toUtf8())
        .attribute(QNetworkRequest::CookieLoadControlAttribute,
                   QNetworkRequest::Manual)
        .attribute(QNetworkRequest::CookieSaveControlAttribute,
                   QNetworkRequest::Manual)
        .timeout(15000)
        .onSuccess([self, argJson, isAnimateAction, allowRediscover,
                    parseActionReply, onSuccess,
                    onError](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            const auto parsed = parseActionReply(result.getData());
            if (!parsed)
            {
                if (allowRediscover)
                {
                    self->discoverModdexActionIds(
                        [self, argJson, isAnimateAction, onSuccess,
                         onError](bool ok) {
                            if (!self)
                            {
                                return;
                            }
                            if (!ok)
                            {
                                onError(QStringLiteral(
                                    "Moddex updated its site. Try again later."));
                                return;
                            }
                            const auto nextId = isAnimateAction
                                                    ? self->moddexAnimateActionId_
                                                    : self->moddexSelectActionId_;
                            self->moddexServerAction(nextId, argJson,
                                                     isAnimateAction, false,
                                                     onSuccess, onError);
                        });
                    return;
                }
                onError(QStringLiteral("Unexpected response from Moddex."));
                return;
            }
            if (!parsed->value(QStringLiteral("ok")).toBool())
            {
                const auto err = parsed->value(QStringLiteral("error"))
                                     .toString()
                                     .trimmed();
                onError(err.isEmpty() ? QStringLiteral("Moddex rejected change.")
                                      : err);
                return;
            }
            onSuccess(*parsed);
        })
        .onError([self, argJson, isAnimateAction, allowRediscover, onSuccess,
                  onError](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            if (allowRediscover &&
                (result.status() == 404 || result.status() == 500))
            {
                self->discoverModdexActionIds(
                    [self, argJson, isAnimateAction, onSuccess,
                     onError](bool ok) {
                        if (!self)
                        {
                            return;
                        }
                        if (!ok)
                        {
                            onError(QStringLiteral(
                                "Moddex updated its site. Try again later."));
                            return;
                        }
                        const auto nextId = isAnimateAction
                                                ? self->moddexAnimateActionId_
                                                : self->moddexSelectActionId_;
                        self->moddexServerAction(nextId, argJson,
                                                 isAnimateAction, false,
                                                 onSuccess, onError);
                    });
                return;
            }
            onError(result.formatError());
        })
        .execute();
}

void TwitchBadgePickerDialog::rebuildModdex()
{
    const bool connected = !this->moddexCookie_.isEmpty();

    auto *headerRow = new QWidget(this->contentWidget_);
    auto *header = new QHBoxLayout(headerRow);
    header->setContentsMargins(0, 0, 0, 0);
    auto *texts = new QVBoxLayout();
    texts->setSpacing(0);
    auto *title = new QLabel(QStringLiteral("Moddex badges"),
                             this->contentWidget_);
    title->setObjectName("TwitchBadgePickerSectionLabel");
    texts->addWidget(title);
    auto *hint = new QLabel(
        connected ? QStringLiteral("Click a badge to wear it in chat.")
                  : QStringLiteral("Connect Moddex to choose your badge."),
        this->contentWidget_);
    hint->setWordWrap(true);
    texts->addWidget(hint);
    header->addLayout(texts, 1);

    auto *connectButton =
        new QPushButton(connected ? "Disconnect" : "Connect", headerRow);
    connectButton->setCursor(Qt::PointingHandCursor);
    connectButton->setEnabled(!this->moddexLoading_ && !this->actionInFlight_);
    QObject::connect(connectButton, &QPushButton::clicked, this,
                     [this, connected] {
                         QTimer::singleShot(0, this, [this, connected] {
                             if (connected)
                             {
                                 this->disconnectModdex();
                             }
                             else
                             {
                                 this->connectModdex();
                             }
                         });
                     });
    header->addWidget(connectButton, 0, Qt::AlignTop);
    this->contentLayout_->addWidget(headerRow);

    if (!connected || this->moddexLoading_ || !this->moddexLoaded_)
    {
        return;
    }

    if (this->moddexPatron_)
    {
        auto *animToggle = new BadgePickerToggleSwitch(this->contentWidget_);
        animToggle->setChecked(this->moddexAnimate_);
        animToggle->setEnabled(!this->actionInFlight_);
        animToggle->updateMetrics(this->scale());
        QObject::connect(animToggle, &QPushButton::clicked, this,
                         [this](bool checked) {
                             this->setModdexAnimate(checked);
                         });
        this->contentLayout_->addWidget(
            makeSettingRow(QStringLiteral("Animated in chat"), animToggle,
                           this->contentWidget_, this->scale()));
    }

    if (this->moddexBadges_.isEmpty())
    {
        this->contentLayout_->addWidget(makeEmptyListLabel(
            QStringLiteral("You don't have any Moddex badges yet."),
            this->contentWidget_));
        return;
    }

    const auto needle = this->searchQuery_.trimmed();
    const int gridColumns = this->badgeGridColumns();
    auto *gridWidget = new QWidget(this->contentWidget_);
    auto *grid = new QGridLayout(gridWidget);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(BADGE_GRID_SPACING);

    int row = 0;
    int col = 0;
    const auto next = [&] {
        if (++col >= gridColumns)
        {
            col = 0;
            ++row;
        }
    };

    if (needle.isEmpty())
    {
        auto *noBadgeTile = new NoBadgeTileButton(gridWidget);
        noBadgeTile->setToolTip(QStringLiteral("No Moddex badge"));
        noBadgeTile->setEnabled(!this->actionInFlight_);
        noBadgeTile->setSelected(this->moddexSelected_.isEmpty());
        QObject::connect(noBadgeTile, &QPushButton::clicked, this, [this] {
            this->selectModdex({}, QStringLiteral("none"));
        });
        grid->addWidget(noBadgeTile, row, col);
        next();
    }

    int shown = 0;
    for (const auto &opt : std::as_const(this->moddexBadges_))
    {
        if (!badgeMatchesSearch(opt.badge, needle))
        {
            continue;
        }
        auto *tile = new BadgeTileButton(opt.badge, gridWidget);
        tile->setSelected(this->moddexSelected_ == opt.slug);
        tile->setEnabled(!this->actionInFlight_);
        QObject::connect(tile, &QPushButton::clicked, this, [this, opt] {
            this->selectModdex(opt.slug, opt.name);
        });
        grid->addWidget(tile, row, col);
        ++shown;
        next();
    }

    if (shown == 0 && !needle.isEmpty())
    {
        gridWidget->deleteLater();
        this->contentLayout_->addWidget(makeEmptyListLabel(
            QStringLiteral("No matching badges."), this->contentWidget_));
        return;
    }

    this->contentLayout_->addWidget(gridWidget);
}

void TwitchBadgePickerDialog::selectModdex(const QString &slug,
                                           const QString &name)
{
    if (this->actionInFlight_)
    {
        return;
    }
    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (!account || account->isAnon())
    {
        return;
    }

    const auto userId = account->getUserId();
    const auto prev = this->moddexSelected_;
    const bool anim = this->moddexPatron_ && this->moddexAnimate_;
    QString prevName;
    for (const auto &opt : std::as_const(this->moddexBadges_))
    {
        if (opt.slug == prev)
        {
            prevName = opt.name;
            break;
        }
    }

    this->moddexSelected_ = slug;
    if (auto *provider = getApp()->getModdexBadges())
    {
        provider->setUserBadge(
            userId, slug,
            slug.isEmpty() ? nullptr
                           : ModdexBadges::makeBadgeFromSlug(slug, name, anim));
    }
    this->actionInFlight_ = true;
    this->setStatus(QStringLiteral("Updating Moddex badge..."));
    this->rebuildContent();
    this->updatePreview();

    const QPointer<TwitchBadgePickerDialog> self = this;
    const auto actionId =
        this->moddexSelectActionId_.isEmpty()
            ? QString::fromLatin1(MODDEX_SELECT_ACTION_DEFAULT)
            : this->moddexSelectActionId_;
    const auto argJson = QString::fromUtf8(
        QJsonDocument(QJsonArray{slug.isEmpty() ? QStringLiteral("none") : slug})
            .toJson(QJsonDocument::Compact));

    this->moddexServerAction(
        actionId, argJson, false, true,
        [self, slug, name](const QJsonObject &) {
            if (!self)
            {
                return;
            }
            self->actionInFlight_ = false;
            self->setStatus({});
            if (self->channel_ != nullptr)
            {
                self->channel_->addSystemMessage(
                    slug.isEmpty()
                        ? QStringLiteral("Moddex badge hidden.")
                        : QStringLiteral("Moddex badge set to: %1").arg(name));
            }
            self->rebuildContent();
            self->updatePreview();
        },
        [self, userId, prev, prevName, anim](const QString &error) {
            if (!self)
            {
                return;
            }
            self->actionInFlight_ = false;
            self->moddexSelected_ = prev;
            if (auto *provider = getApp()->getModdexBadges())
            {
                provider->setUserBadge(
                    userId, prev,
                    prev.isEmpty()
                        ? nullptr
                        : ModdexBadges::makeBadgeFromSlug(prev, prevName, anim));
            }
            self->setStatus(
                QStringLiteral("Could not change Moddex badge: %1").arg(error),
                true);
            self->rebuildContent();
            self->updatePreview();
        });
}

void TwitchBadgePickerDialog::setModdexAnimate(bool on)
{
    if (this->actionInFlight_ || !this->moddexPatron_)
    {
        return;
    }
    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (!account || account->isAnon())
    {
        return;
    }

    const auto userId = account->getUserId();
    const bool prev = this->moddexAnimate_;
    this->moddexAnimate_ = on;
    for (auto &opt : this->moddexBadges_)
    {
        opt.badge = makeSimpleGqlBadge(
            opt.slug, opt.name, moddexBadgeImageUrl(opt.slug, on, 1),
            moddexBadgeImageUrl(opt.slug, on, 2),
            moddexBadgeImageUrl(opt.slug, on, 4));
    }
    if (!this->moddexSelected_.isEmpty())
    {
        QString selectedName;
        for (const auto &opt : std::as_const(this->moddexBadges_))
        {
            if (opt.slug == this->moddexSelected_)
            {
                selectedName = opt.name;
                break;
            }
        }
        if (auto *provider = getApp()->getModdexBadges())
        {
            provider->setUserBadge(userId, this->moddexSelected_,
                                   ModdexBadges::makeBadgeFromSlug(
                                       this->moddexSelected_, selectedName, on));
        }
    }
    this->actionInFlight_ = true;
    this->setStatus(QStringLiteral("Updating Moddex animation..."));
    this->rebuildContent();
    this->updatePreview();

    const QPointer<TwitchBadgePickerDialog> self = this;
    const auto actionId =
        this->moddexAnimateActionId_.isEmpty()
            ? QString::fromLatin1(MODDEX_ANIMATE_ACTION_DEFAULT)
            : this->moddexAnimateActionId_;
    const auto argJson = QString::fromUtf8(
        QJsonDocument(QJsonArray{on}).toJson(QJsonDocument::Compact));

    this->moddexServerAction(
        actionId, argJson, true, true,
        [self](const QJsonObject &) {
            if (!self)
            {
                return;
            }
            self->actionInFlight_ = false;
            self->setStatus({});
            self->rebuildContent();
            self->updatePreview();
        },
        [self, userId, prev](const QString &error) {
            if (!self)
            {
                return;
            }
            self->actionInFlight_ = false;
            self->moddexAnimate_ = prev;
            for (auto &opt : self->moddexBadges_)
            {
                opt.badge = makeSimpleGqlBadge(
                    opt.slug, opt.name, moddexBadgeImageUrl(opt.slug, prev, 1),
                    moddexBadgeImageUrl(opt.slug, prev, 2),
                    moddexBadgeImageUrl(opt.slug, prev, 4));
            }
            if (!self->moddexSelected_.isEmpty())
            {
                QString selectedName;
                for (const auto &opt : std::as_const(self->moddexBadges_))
                {
                    if (opt.slug == self->moddexSelected_)
                    {
                        selectedName = opt.name;
                        break;
                    }
                }
                if (auto *provider = getApp()->getModdexBadges())
                {
                    provider->setUserBadge(
                        userId, self->moddexSelected_,
                        ModdexBadges::makeBadgeFromSlug(
                            self->moddexSelected_, selectedName, prev));
                }
            }
            self->setStatus(
                QStringLiteral("Could not change Moddex animation: %1")
                    .arg(error),
                true);
            self->rebuildContent();
            self->updatePreview();
        });
}

void TwitchBadgePickerDialog::loadBetterino(bool force, bool preserveStatus)
{
    if (this->betterinoLoading_ || (this->betterinoLoaded_ && !force))
    {
        return;
    }

    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (!account || account->isAnon())
    {
        if (!preserveStatus)
        {
            this->setStatus(
                QStringLiteral("Log in with Twitch to pick a Betterino badge."),
                true);
        }
        this->rebuildContent();
        return;
    }

    if (!this->betterinoCredentialRead_)
    {
        this->betterinoLoading_ = true;
        if (!preserveStatus)
        {
            this->setStatus(QStringLiteral("Loading Betterino..."));
        }
        this->rebuildContent();
        Credentials::instance().get(
            QString::fromLatin1(BETTERINO_CREDENTIAL_PROVIDER),
            account->getUserId(), this, [this](const QString &cred) {
                this->betterinoCredentialRead_ = true;
                this->betterinoCredential_ = cred;
                this->betterinoCsrf_.clear();
                this->betterinoSiteUserId_.clear();
                this->betterinoCanWearAll_.reset();
                this->betterinoLoading_ = false;
                this->setStatus({});
                this->loadBetterino(true);
            });
        return;
    }

    const bool backgroundRefresh = preserveStatus && this->betterinoLoaded_;
    this->betterinoLoading_ = true;
    if (!preserveStatus)
    {
        this->setStatus(QStringLiteral("Loading Betterino badges..."));
    }
    if (!backgroundRefresh)
    {
        this->rebuildContent();
    }

    const auto twitchUserId = account->getUserId();
    if (this->betterinoCredential_.startsWith(BETTERINO_COOKIE_PREFIX))
    {
        const QPointer<TwitchBadgePickerDialog> self = this;
        const auto sid =
            this->betterinoCredential_.mid(BETTERINO_COOKIE_PREFIX.size());
        const auto sendUserProxy = [self, sid, twitchUserId, preserveStatus](
                                       const QString &csrf, bool allowRetry,
                                       auto &&selfRef) -> void {
            if (!self)
            {
                return;
            }
            const auto pathId = self->betterinoSiteUserId_.isEmpty()
                                    ? twitchUserId
                                    : self->betterinoSiteUserId_;
            NetworkRequest(QUrl(QString::fromLatin1(BETTERINO_PROXY_URL)),
                           NetworkRequestType::Post)
                .header("Cookie", "PHPSESSID=" + sid.toUtf8())
                .header("X-CSRF-Token", csrf.toUtf8())
                .header("Origin", BETTERINO_ORIGIN)
                .header("Referer", BETTERINO_SITE_URL)
                .attribute(QNetworkRequest::CookieLoadControlAttribute,
                           QNetworkRequest::Manual)
                .attribute(QNetworkRequest::CookieSaveControlAttribute,
                           QNetworkRequest::Manual)
                .json(QJsonObject{
                    {QStringLiteral("_path"),
                     QStringLiteral("/user/") + pathId},
                    {QStringLiteral("_method"), QStringLiteral("GET")},
                    {QStringLiteral("_body"), QJsonValue(QJsonValue::Null)},
                })
                .timeout(15000)
                .onSuccess([self, twitchUserId,
                            preserveStatus](const NetworkResult &result) {
                    if (!self)
                    {
                        return;
                    }
                    const auto root = result.parseJson();
                    if (root.value(QStringLiteral("success")).toBool() &&
                        root.value(QStringLiteral("data")).isObject())
                    {
                        self->applyBetterinoUserData(
                            root.value(QStringLiteral("data")).toObject(),
                            twitchUserId, preserveStatus);
                        return;
                    }
                    self->fetchBetterinoPublicUser(twitchUserId,
                                                   preserveStatus);
                })
                .onError([self, sid, twitchUserId, preserveStatus, allowRetry,
                          selfRef](const NetworkResult &result) mutable {
                    if (!self)
                    {
                        return;
                    }
                    if (result.status() == 403 && allowRetry)
                    {
                        self->betterinoCsrf_.clear();
                        self->fetchBetterinoCsrf(
                            sid,
                            [self, selfRef](const QString &freshCsrf) mutable {
                                if (!self)
                                {
                                    return;
                                }
                                self->betterinoCsrf_ = freshCsrf;
                                selfRef(freshCsrf, false, selfRef);
                            },
                            [self, twitchUserId,
                             preserveStatus](const QString &error) {
                                if (!self)
                                {
                                    return;
                                }
                                if (!preserveStatus)
                                {
                                    self->setStatus(error, true);
                                }
                                self->fetchBetterinoPublicUser(twitchUserId,
                                                               true);
                            });
                        return;
                    }
                    if (result.status() == 401)
                    {
                        self->betterinoCsrf_.clear();
                        if (!preserveStatus)
                        {
                            self->setStatus(
                                QStringLiteral("Your Betterino session expired. "
                                               "Click Connect to sign in "
                                               "again."),
                                true);
                        }
                        self->fetchBetterinoPublicUser(twitchUserId, true);
                        return;
                    }
                    self->fetchBetterinoPublicUser(twitchUserId,
                                                   preserveStatus);
                })
                .execute();
        };

        if (!this->betterinoCsrf_.isEmpty())
        {
            sendUserProxy(this->betterinoCsrf_, true, sendUserProxy);
        }
        else
        {
            this->fetchBetterinoCsrf(
                sid,
                [self, sendUserProxy](const QString &csrf) mutable {
                    if (!self)
                    {
                        return;
                    }
                    self->betterinoCsrf_ = csrf;
                    sendUserProxy(csrf, false, sendUserProxy);
                },
                [self, twitchUserId, preserveStatus](const QString &error) {
                    if (!self)
                    {
                        return;
                    }
                    self->betterinoCsrf_.clear();
                    if (!preserveStatus)
                    {
                        self->setStatus(error, true);
                    }
                    self->fetchBetterinoPublicUser(twitchUserId, true);
                });
        }
        return;
    }

    this->fetchBetterinoPublicUser(twitchUserId, preserveStatus);
}

void TwitchBadgePickerDialog::fetchBetterinoCsrf(
    const QString &phpSessionId,
    const std::function<void(const QString &csrf)> &onSuccess,
    const std::function<void(const QString &error)> &onError)
{
    const QPointer<TwitchBadgePickerDialog> self = this;
    NetworkRequest(QUrl(QString::fromLatin1(BETTERINO_SITE_URL)))
        .header("Cookie", "PHPSESSID=" + phpSessionId.toUtf8())
        .attribute(QNetworkRequest::CookieLoadControlAttribute,
                   QNetworkRequest::Manual)
        .attribute(QNetworkRequest::CookieSaveControlAttribute,
                   QNetworkRequest::Manual)
        .timeout(15000)
        .onSuccess([self, onSuccess, onError](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            const auto html = QString::fromUtf8(result.getData());
            static const QRegularExpression signedInRe(
                QStringLiteral(R"("signedIn"\s*:\s*true\b)"));
            if (!signedInRe.match(html).hasMatch())
            {
                onError(QStringLiteral(
                    "Your Betterino session expired. Click Connect to sign in "
                    "again."));
                return;
            }
            static const QRegularExpression csrfRe(
                QStringLiteral(R"re("csrf"\s*:\s*"([0-9a-fA-F]+)")re"));
            const auto match = csrfRe.match(html);
            if (!match.hasMatch())
            {
                onError(
                    QStringLiteral("Could not read Betterino CSRF token."));
                return;
            }
            static const QRegularExpression userIdRe(
                QStringLiteral(R"re("userId"\s*:\s*(\d+))re"));
            const auto userIdMatch = userIdRe.match(html);
            if (userIdMatch.hasMatch() &&
                userIdMatch.captured(1).toLongLong() > 0)
            {
                self->betterinoSiteUserId_ = userIdMatch.captured(1);
            }
            onSuccess(match.captured(1));
        })
        .onError([self, onError](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            onError(result.formatError());
        })
        .execute();
}

void TwitchBadgePickerDialog::connectBetterino()
{
    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (!account || account->isAnon())
    {
        this->setStatus(
            QStringLiteral("Log in with Twitch to connect Betterino."), true);
        this->rebuildContent();
        return;
    }

    const QPointer<TwitchBadgePickerDialog> self = this;
    const auto pasted = this->askForToken(
        QStringLiteral("Betterino"), {}, QString::fromLatin1(BETTERINO_SITE_URL),
        QStringLiteral(
            "1. Click \"Open Betterino\" and sign in there with Twitch.\n"
            "2. Open the developer tools (F12) and go to Application (or "
            "Storage), then Cookies, then https://betterino.com.\n"
            "3. Copy the value of PHPSESSID and paste it below.\n"
            "   (Alternatively, paste a bt_session_... token or a token from "
            "betterino.com/login/.)\n\n"
            "It stays on this device. If your Betterino session expires, "
            "connect it again."),
        QStringLiteral("PHPSESSID cookie or Betterino token"));
    if (!self || !pasted)
    {
        return;
    }

    auto value = pasted->trimmed();
    if (value.startsWith(QStringLiteral("betterino://"), Qt::CaseInsensitive))
    {
        value = QUrlQuery(QUrl(value))
                    .queryItemValue(QStringLiteral("token"))
                    .trimmed();
    }
    if (value.isEmpty())
    {
        this->setStatus(
            QStringLiteral("Paste a valid Betterino PHPSESSID or token."),
            true);
        this->rebuildContent();
        return;
    }

    const auto userId = account->getUserId();
    const auto saveCredential = [self, userId](const QString &stored,
                                               const QString &csrf = {}) {
        if (!self)
        {
            return;
        }
        self->betterinoCredential_ = stored;
        self->betterinoCredentialRead_ = true;
        self->betterinoCsrf_ = csrf;
        if (!stored.startsWith(BETTERINO_COOKIE_PREFIX))
        {
            self->betterinoSiteUserId_.clear();
        }
        self->betterinoCanWearAll_.reset();
        self->actionInFlight_ = false;
        Credentials::instance().set(
            QString::fromLatin1(BETTERINO_CREDENTIAL_PROVIDER), userId, stored);
        self->setStatus({});
        self->loadBetterino(true);
    };

    this->actionInFlight_ = true;
    this->setStatus(QStringLiteral("Verifying Betterino login..."));
    this->rebuildContent();

    if (value.startsWith(QStringLiteral("bt_session_")))
    {
        NetworkRequest(QString::fromLatin1(BETTERINO_AUTH_ME_URL))
            .header("Accept", "application/json")
            .header("X-Betterino-Token", value.toUtf8())
            .timeout(15000)
            .onSuccess([self, value,
                        saveCredential](const NetworkResult &result) {
                if (!self)
                {
                    return;
                }
                const auto root = result.parseJson();
                if (root.value(QStringLiteral("success")).toBool())
                {
                    saveCredential(value);
                    return;
                }
                self->actionInFlight_ = false;
                const auto err =
                    root.value(QStringLiteral("error")).toString().trimmed();
                self->setStatus(
                    QStringLiteral("Betterino login rejected: %1")
                        .arg(err.isEmpty() ? QStringLiteral("Invalid token")
                                           : err),
                    true);
                self->rebuildContent();
            })
            .onError([self](const NetworkResult &result) {
                if (!self)
                {
                    return;
                }
                self->actionInFlight_ = false;
                const auto err = result.parseJson()
                                     .value(QStringLiteral("error"))
                                     .toString()
                                     .trimmed();
                self->setStatus(
                    QStringLiteral("Betterino login failed: %1")
                        .arg(err.isEmpty() ? result.formatError() : err),
                    true);
                self->rebuildContent();
            })
            .execute();
        return;
    }

    if (value.startsWith(QStringLiteral("PHPSESSID="), Qt::CaseInsensitive))
    {
        const auto sid = sanitizeBetterinoSessionId(value);
        this->fetchBetterinoCsrf(
            sid,
            [saveCredential, sid](const QString &csrf) {
                saveCredential(BETTERINO_COOKIE_PREFIX.toString() + sid, csrf);
            },
            [self](const QString &error) {
                if (!self)
                {
                    return;
                }
                self->actionInFlight_ = false;
                self->setStatus(error, true);
                self->rebuildContent();
            });
        return;
    }

    // Bare string: try exchanging as a Betterino Twitch token first, then
    // fall back to treating it as a PHPSESSID cookie value.
    const auto sidCandidate = sanitizeBetterinoSessionId(value);
    NetworkRequest(QString::fromLatin1(BETTERINO_AUTH_TWITCH_URL),
                   NetworkRequestType::Post)
        .header("Accept", "application/json")
        .json(QJsonObject{
            {QStringLiteral("access_token"), value},
        })
        .timeout(15000)
        .onSuccess([self, sidCandidate,
                    saveCredential](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            const auto root = result.parseJson();
            const auto sessionToken = root.value(QStringLiteral("auth"))
                                          .toObject()
                                          .value(QStringLiteral("session_token"))
                                          .toString()
                                          .trimmed();
            if (root.value(QStringLiteral("success")).toBool() &&
                !sessionToken.isEmpty())
            {
                saveCredential(sessionToken);
                return;
            }
            self->fetchBetterinoCsrf(
                sidCandidate,
                [saveCredential, sidCandidate](const QString &csrf) {
                    saveCredential(
                        BETTERINO_COOKIE_PREFIX.toString() + sidCandidate,
                        csrf);
                },
                [self](const QString &) {
                    if (!self)
                    {
                        return;
                    }
                    self->actionInFlight_ = false;
                    self->setStatus(
                        QStringLiteral(
                            "Could not verify that Betterino PHPSESSID cookie "
                            "or token. Make sure you are signed in on "
                            "betterino.com/badges/ and try again."),
                        true);
                    self->rebuildContent();
                });
        })
        .onError([self, sidCandidate, saveCredential](const NetworkResult &) {
            if (!self)
            {
                return;
            }
            self->fetchBetterinoCsrf(
                sidCandidate,
                [saveCredential, sidCandidate](const QString &csrf) {
                    saveCredential(
                        BETTERINO_COOKIE_PREFIX.toString() + sidCandidate,
                        csrf);
                },
                [self](const QString &) {
                    if (!self)
                    {
                        return;
                    }
                    self->actionInFlight_ = false;
                    self->setStatus(
                        QStringLiteral(
                            "Could not verify that Betterino PHPSESSID cookie "
                            "or token. Make sure you are signed in on "
                            "betterino.com/badges/ and try again."),
                        true);
                    self->rebuildContent();
                });
        })
        .execute();
}

void TwitchBadgePickerDialog::disconnectBetterino()
{
    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (account && !account->isAnon())
    {
        Credentials::instance().erase(
            QString::fromLatin1(BETTERINO_CREDENTIAL_PROVIDER),
            account->getUserId());
    }
    this->betterinoCredential_.clear();
    this->betterinoCsrf_.clear();
    this->betterinoSiteUserId_.clear();
    this->betterinoCanWearAll_.reset();
    this->setStatus({});
    this->rebuildContent();
}

void TwitchBadgePickerDialog::selectBetterino(const QJsonObject &body,
                                              const QString &doneMessage,
                                              bool requiresPlan,
                                              bool allowRetry)
{
    if (this->actionInFlight_ && allowRetry)
    {
        return;
    }

    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (!account || account->isAnon())
    {
        return;
    }

    if (this->betterinoCredential_.isEmpty())
    {
        QTimer::singleShot(0, this, [this] {
            this->connectBetterino();
        });
        return;
    }

    const auto userId = account->getUserId();
    this->actionInFlight_ = true;
    this->setStatus(QStringLiteral("Updating Betterino badge..."));
    this->rebuildContent();

    const QPointer<TwitchBadgePickerDialog> self = this;
    const auto handleResponse = [self, userId, body, doneMessage,
                                 requiresPlan](const NetworkResult &result) {
        if (!self)
        {
            return;
        }
        const auto root = result.parseJson();
        if (!root.value(QStringLiteral("success")).toBool())
        {
            const auto err =
                root.value(QStringLiteral("error")).toString().trimmed();
            qCWarning(chatterinoApp) << "[Betterino] select rejected:" << err;
            self->actionInFlight_ = false;
            self->setStatus(
                QStringLiteral("Could not change Betterino badge: %1")
                    .arg(err.isEmpty() ? QStringLiteral("Unknown error") : err),
                true);
            self->rebuildContent();
            self->loadBetterino(true, true);
            return;
        }

        const auto resObj =
            root.value(QStringLiteral("result")).isObject()
                ? root.value(QStringLiteral("result")).toObject()
                : (root.value(QStringLiteral("data")).isObject()
                       ? root.value(QStringLiteral("data")).toObject()
                       : root);
        QJsonObject selected;
        if (resObj.value(QStringLiteral("selected_badge")).isObject())
        {
            selected = resObj.value(QStringLiteral("selected_badge")).toObject();
        }
        auto resType =
            resObj.value(QStringLiteral("selected_type")).toString().trimmed();
        if (resType.isEmpty())
        {
            resType = selected.value(QStringLiteral("selected_type"))
                          .toString()
                          .trimmed();
        }
        if (resType == QStringLiteral("none"))
        {
            selected = {};
        }
        else if (!selected.isEmpty() &&
                 !selected.contains(QStringLiteral("selected_type")) &&
                 !resType.isEmpty())
        {
            selected.insert(QStringLiteral("selected_type"), resType);
        }

        if (!betterinoSelectionConfirmed(body, resType, selected))
        {
            qCWarning(chatterinoApp)
                << "[Betterino] select not confirmed by server; requested type="
                << body.value(QStringLiteral("selected_type")).toString()
                << "got type=" << resType;
            self->applyBetterinoSelected(selected);
            if (auto *provider = getApp()->getBetterinoBadges())
            {
                if (selected.isEmpty())
                {
                    provider->setUserBadge(userId, std::nullopt);
                }
                else if (auto parsed =
                             BetterinoBadges::parseSelectedBadge(selected))
                {
                    provider->setUserBadge(userId, std::move(parsed));
                }
            }
            self->actionInFlight_ = false;
            if (requiresPlan ||
                (self->betterinoCanWearAll_.has_value() &&
                 !*self->betterinoCanWearAll_ &&
                 body.value(QStringLiteral("selected_type")).toString() !=
                     QStringLiteral("none")))
            {
                self->setStatus(
                    QStringLiteral("This badge requires an active Betterino+ "
                                   "plan to wear."),
                    true);
            }
            else
            {
                self->setStatus(
                    QStringLiteral("Betterino did not confirm the badge "
                                   "change. Check if this badge requires "
                                   "Betterino+ or try reconnecting."),
                    true);
            }
            self->rebuildContent();
            self->updatePreview();
            self->loadBetterino(true, true);
            return;
        }

        self->applyBetterinoSelected(selected);
        if (auto *provider = getApp()->getBetterinoBadges())
        {
            if (selected.isEmpty())
            {
                provider->setUserBadge(userId, std::nullopt);
            }
            else if (auto parsed =
                         BetterinoBadges::parseSelectedBadge(selected))
            {
                provider->setUserBadge(userId, std::move(parsed));
            }
        }

        self->actionInFlight_ = false;
        self->setStatus({});
        if (self->channel_ != nullptr)
        {
            self->channel_->addSystemMessage(doneMessage);
        }
        self->rebuildContent();
        self->updatePreview();
        self->loadBetterino(true, true);
    };

    if (this->betterinoCredential_.startsWith(BETTERINO_COOKIE_PREFIX))
    {
        const auto sid =
            this->betterinoCredential_.mid(BETTERINO_COOKIE_PREFIX.size());
        const auto sendProxy = [self, sid, body, doneMessage, requiresPlan,
                                allowRetry,
                                handleResponse](const QString &csrf) {
            if (!self)
            {
                return;
            }
            NetworkRequest(QUrl(QString::fromLatin1(BETTERINO_PROXY_URL)),
                           NetworkRequestType::Post)
                .header("Cookie", "PHPSESSID=" + sid.toUtf8())
                .header("X-CSRF-Token", csrf.toUtf8())
                .header("Origin", BETTERINO_ORIGIN)
                .header("Referer", BETTERINO_SITE_URL)
                .attribute(QNetworkRequest::CookieLoadControlAttribute,
                           QNetworkRequest::Manual)
                .attribute(QNetworkRequest::CookieSaveControlAttribute,
                           QNetworkRequest::Manual)
                .json(QJsonObject{
                    {QStringLiteral("_path"),
                     QStringLiteral("/users/badges/select")},
                    {QStringLiteral("_method"), QStringLiteral("POST")},
                    {QStringLiteral("_body"), body},
                })
                .timeout(15000)
                .onSuccess(handleResponse)
                .onError([self, body, doneMessage, requiresPlan,
                          allowRetry](const NetworkResult &result) {
                    if (!self)
                    {
                        return;
                    }
                    if (result.status() == 403 && allowRetry)
                    {
                        self->betterinoCsrf_.clear();
                        self->selectBetterino(body, doneMessage, requiresPlan,
                                              false);
                        return;
                    }
                    self->actionInFlight_ = false;
                    if (result.status() == 401)
                    {
                        self->betterinoCsrf_.clear();
                        self->setStatus(
                            QStringLiteral(
                                "Your Betterino session expired. Click Connect "
                                "to sign in again."),
                            true);
                    }
                    else
                    {
                        const auto err = result.parseJson()
                                             .value(QStringLiteral("error"))
                                             .toString()
                                             .trimmed();
                        self->setStatus(
                            QStringLiteral(
                                "Could not change Betterino badge: %1")
                                .arg(err.isEmpty() ? result.formatError()
                                                   : err),
                            true);
                    }
                    self->rebuildContent();
                })
                .execute();
        };

        if (!this->betterinoCsrf_.isEmpty())
        {
            sendProxy(this->betterinoCsrf_);
        }
        else
        {
            this->fetchBetterinoCsrf(
                sid,
                [self, sendProxy](const QString &csrf) {
                    if (!self)
                    {
                        return;
                    }
                    self->betterinoCsrf_ = csrf;
                    sendProxy(csrf);
                },
                [self](const QString &error) {
                    if (!self)
                    {
                        return;
                    }
                    self->actionInFlight_ = false;
                    self->setStatus(error, true);
                    self->rebuildContent();
                });
        }
        return;
    }

    NetworkRequest(QString::fromLatin1(BETTERINO_SELECT_BADGE_URL),
                   NetworkRequestType::Post)
        .header("Accept", "application/json")
        .header("X-Betterino-Token", this->betterinoCredential_.toUtf8())
        .json(body)
        .timeout(15000)
        .onSuccess(handleResponse)
        .onError([self](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            self->actionInFlight_ = false;
            if (result.status() == 401)
            {
                self->setStatus(
                    QStringLiteral(
                        "Your Betterino session expired. Click Connect to sign "
                        "in again."),
                    true);
            }
            else
            {
                const auto err = result.parseJson()
                                     .value(QStringLiteral("error"))
                                     .toString()
                                     .trimmed();
                self->setStatus(
                    QStringLiteral("Could not change Betterino badge: %1")
                        .arg(err.isEmpty() ? result.formatError() : err),
                    true);
            }
            self->rebuildContent();
        })
        .execute();
}

void TwitchBadgePickerDialog::rebuildBetterino()
{
    if (!this->betterinoLoaded_)
    {
        return;
    }

    const bool connected = !this->betterinoCredential_.isEmpty();
    const bool planRestricted =
        this->betterinoCanWearAll_.has_value() && !*this->betterinoCanWearAll_;
    auto *headerRow = new QWidget(this->contentWidget_);
    auto *header = new QHBoxLayout(headerRow);
    header->setContentsMargins(0, 0, 0, 0);
    auto *texts = new QVBoxLayout();
    texts->setSpacing(0);
    auto *title = new QLabel(QStringLiteral("Betterino badges"),
                             this->contentWidget_);
    title->setObjectName("TwitchBadgePickerSectionLabel");
    texts->addWidget(title);

    QString hintText;
    if (!connected)
    {
        hintText = QStringLiteral("Connect Betterino to change your badge, "
                                  "Tomoe level, or frame in chat.");
    }
    else if (planRestricted)
    {
        hintText = QStringLiteral("Click badges to change what you wear in "
                                  "chat. Some badges require Betterino+ to "
                                  "wear.");
    }
    else
    {
        hintText = QStringLiteral("Click badges, Tomoe levels, or frames to "
                                  "change what you wear in chat.");
    }
    auto *hint = new QLabel(hintText, this->contentWidget_);
    hint->setWordWrap(true);
    texts->addWidget(hint);
    header->addLayout(texts, 1);

    auto *connectButton =
        new QPushButton(connected ? "Disconnect" : "Connect", headerRow);
    connectButton->setCursor(Qt::PointingHandCursor);
    connectButton->setEnabled(!this->betterinoLoading_ &&
                              !this->actionInFlight_);
    QObject::connect(connectButton, &QPushButton::clicked, this,
                     [this, connected] {
                         QTimer::singleShot(0, this, [this, connected] {
                             if (connected)
                             {
                                 this->disconnectBetterino();
                             }
                             else
                             {
                                 this->connectBetterino();
                             }
                         });
                     });
    header->addWidget(connectButton, 0, Qt::AlignTop);
    this->contentLayout_->addWidget(headerRow);

    if (this->betterinoNoAccount_)
    {
        this->contentLayout_->addWidget(makeEmptyListLabel(
            QStringLiteral("You don't have a Betterino account yet. Sign in "
                           "on betterino.com to unlock badges."),
            this->contentWidget_));
        return;
    }

    if (this->betterinoBadges_.isEmpty() &&
        this->betterinoCollectors_.isEmpty())
    {
        this->contentLayout_->addWidget(makeEmptyListLabel(
            QStringLiteral("You don't have any Betterino badges yet. Unlock "
                           "them on betterino.com."),
            this->contentWidget_));
        return;
    }

    const auto makeUserBadgePayload = [](int id, int level, bool spin,
                                         int frameId) {
        QJsonObject obj{
            {QStringLiteral("selected_type"), QStringLiteral("user_badge")},
            {QStringLiteral("id"), id},
            {QStringLiteral("tomoe_level"), level},
        };
        if (spin)
        {
            obj.insert(QStringLiteral("t6"), true);
        }
        if (frameId > 0)
        {
            obj.insert(QStringLiteral("frame_id"), frameId);
        }
        return obj;
    };

    const auto makeCollectorPayload = [](int id, int frameId) {
        QJsonObject obj{
            {QStringLiteral("selected_type"),
             QStringLiteral("collector_badge")},
            {QStringLiteral("id"), id},
        };
        if (frameId > 0)
        {
            obj.insert(QStringLiteral("frame_id"), frameId);
        }
        return obj;
    };

    const auto addSectionTitle = [this](const QString &text) {
        auto *label = new QLabel(text, this->contentWidget_);
        label->setObjectName("TwitchBadgePickerSectionLabel");
        this->contentLayout_->addWidget(label);
    };

    const auto needle = this->searchQuery_.trimmed();
    const int gridColumns = this->badgeGridColumns();
    const bool nothingSelected =
        this->betterinoSelectedType_.isEmpty() ||
        this->betterinoSelectedType_ == QStringLiteral("none");

    // Section 1: Betterino badges
    auto *gridWidget = new QWidget(this->contentWidget_);
    auto *grid = new QGridLayout(gridWidget);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(BADGE_GRID_SPACING);

    int row = 0;
    int col = 0;
    const auto nextCell = [&] {
        if (++col >= gridColumns)
        {
            col = 0;
            ++row;
        }
    };

    if (needle.isEmpty())
    {
        auto *noBadgeTile = new NoBadgeTileButton(gridWidget);
        noBadgeTile->setToolTip(QStringLiteral("No Betterino badge"));
        noBadgeTile->setEnabled(!this->actionInFlight_);
        noBadgeTile->setSelected(nothingSelected);
        QObject::connect(noBadgeTile, &QPushButton::clicked, this, [this] {
            this->selectBetterino(
                QJsonObject{{QStringLiteral("selected_type"),
                             QStringLiteral("none")}},
                QStringLiteral("Betterino badge hidden."));
        });
        grid->addWidget(noBadgeTile, row, col);
        nextCell();
    }

    int shownBadges = 0;
    for (const auto &owned : std::as_const(this->betterinoBadges_))
    {
        if (!badgeMatchesSearch(owned.badge, needle))
        {
            continue;
        }
        auto *tile = new BadgeTileButton(owned.badge, gridWidget);
        const bool isSelected =
            this->betterinoSelectedType_ == QStringLiteral("user_badge") &&
            this->betterinoSelectedId_ == owned.id;
        const bool badgeNeedsPlan = planRestricted && !owned.wearAlways;
        if (badgeNeedsPlan)
        {
            tile->setToolTip(
                QStringLiteral("%1 (Requires Betterino+)").arg(owned.name));
        }
        tile->setSelected(isSelected);
        tile->setEnabled(!this->actionInFlight_);
        QObject::connect(
            tile, &QPushButton::clicked, this,
            [this, owned, isSelected, badgeNeedsPlan, makeUserBadgePayload] {
                const int level =
                    isSelected ? std::clamp(this->betterinoSelectedTomoe_, 0,
                                            owned.ownedTomoeLevel)
                               : owned.ownedTomoeLevel;
                const bool spin = isSelected && owned.t6Unlocked &&
                                  this->betterinoSelectedT6_;
                this->selectBetterino(
                    makeUserBadgePayload(owned.id, level, spin,
                                         this->betterinoSelectedFrameId_),
                    QStringLiteral("Betterino badge set to: %1")
                        .arg(owned.name),
                    badgeNeedsPlan);
            });
        grid->addWidget(tile, row, col);
        ++shownBadges;
        nextCell();
    }

    if (shownBadges == 0 && !needle.isEmpty())
    {
        gridWidget->deleteLater();
        this->contentLayout_->addWidget(makeEmptyListLabel(
            QStringLiteral("No matching Betterino badges."),
            this->contentWidget_));
    }
    else
    {
        this->contentLayout_->addWidget(gridWidget);
    }

    // Section 2: Tomoe level (for currently selected normal badge)
    if (this->betterinoSelectedType_ == QStringLiteral("user_badge"))
    {
        const auto found = std::ranges::find(
            this->betterinoBadges_, this->betterinoSelectedId_,
            &BetterinoOwnedBadge::id);
        if (found != this->betterinoBadges_.end() &&
            (found->tomoeLevels.size() > 1 || found->t6Unlocked))
        {
            const auto selectedBadge = *found;
            const bool badgeNeedsPlan =
                planRestricted && !selectedBadge.wearAlways;
            addSectionTitle(QStringLiteral("Tomoe level"));

            if (selectedBadge.tomoeLevels.size() > 1)
            {
                auto *tGridWidget = new QWidget(this->contentWidget_);
                auto *tGrid = new QGridLayout(tGridWidget);
                tGrid->setContentsMargins(0, 0, 0, 0);
                tGrid->setSpacing(BADGE_GRID_SPACING);
                int tRow = 0;
                int tCol = 0;
                for (const auto &opt :
                     std::as_const(selectedBadge.tomoeLevels))
                {
                    auto *tile = new BadgeTileButton(opt.badge, tGridWidget);
                    auto tip = QStringLiteral("Tomoe %1 - %2")
                                   .arg(opt.level)
                                   .arg(opt.badge.title);
                    if (badgeNeedsPlan)
                    {
                        tip += QStringLiteral(" (Requires Betterino+)");
                    }
                    tile->setToolTip(tip);
                    tile->setSelected(opt.level ==
                                      this->betterinoSelectedTomoe_);
                    tile->setEnabled(!this->actionInFlight_);
                    QObject::connect(
                        tile, &QPushButton::clicked, this,
                        [this, selectedBadge, level = opt.level, badgeNeedsPlan,
                         makeUserBadgePayload] {
                            const bool spin = selectedBadge.t6Unlocked &&
                                              this->betterinoSelectedT6_;
                            this->selectBetterino(
                                makeUserBadgePayload(
                                    selectedBadge.id, level, spin,
                                    this->betterinoSelectedFrameId_),
                                QStringLiteral(
                                    "Betterino badge set to: %1 (Tomoe %2)")
                                    .arg(selectedBadge.name)
                                    .arg(level),
                                badgeNeedsPlan);
                        });
                    tGrid->addWidget(tile, tRow, tCol);
                    if (++tCol >= gridColumns)
                    {
                        tCol = 0;
                        ++tRow;
                    }
                }
                this->contentLayout_->addWidget(tGridWidget);
            }

            if (selectedBadge.t6Unlocked)
            {
                auto *spinCheck = new QCheckBox(
                    QStringLiteral("Spin animation (T6)"),
                    this->contentWidget_);
                spinCheck->setChecked(this->betterinoSelectedT6_);
                spinCheck->setEnabled(!this->actionInFlight_);
                QObject::connect(
                    spinCheck, &QCheckBox::toggled, this,
                    [this, selectedBadge, badgeNeedsPlan,
                     makeUserBadgePayload](bool on) {
                        const int level =
                            std::clamp(this->betterinoSelectedTomoe_, 0,
                                       selectedBadge.ownedTomoeLevel);
                        this->selectBetterino(
                            makeUserBadgePayload(
                                selectedBadge.id, level, on,
                                this->betterinoSelectedFrameId_),
                            on ? QStringLiteral(
                                     "Betterino spin animation enabled.")
                               : QStringLiteral(
                                     "Betterino spin animation disabled."),
                            badgeNeedsPlan);
                    });
                this->contentLayout_->addWidget(spinCheck);
            }
        }
    }

    // Section 3: Collector badges
    if (!this->betterinoCollectors_.isEmpty())
    {
        addSectionTitle(QStringLiteral("Collector badges"));
        auto *cGridWidget = new QWidget(this->contentWidget_);
        auto *cGrid = new QGridLayout(cGridWidget);
        cGrid->setContentsMargins(0, 0, 0, 0);
        cGrid->setSpacing(BADGE_GRID_SPACING);
        int cRow = 0;
        int cCol = 0;
        int shownCollectors = 0;
        for (const auto &collector : std::as_const(this->betterinoCollectors_))
        {
            if (!badgeMatchesSearch(collector.badge, needle))
            {
                continue;
            }
            auto *tile = new BadgeTileButton(collector.badge, cGridWidget);
            if (planRestricted)
            {
                tile->setToolTip(QStringLiteral("%1 (Requires Betterino+)")
                                     .arg(collector.badge.title));
            }
            tile->setSelected(this->betterinoSelectedType_ ==
                                  QStringLiteral("collector_badge") &&
                              this->betterinoSelectedId_ == collector.id);
            tile->setEnabled(!this->actionInFlight_);
            QObject::connect(
                tile, &QPushButton::clicked, this,
                [this, collector, planRestricted, makeCollectorPayload] {
                    this->selectBetterino(
                        makeCollectorPayload(collector.id,
                                             this->betterinoSelectedFrameId_),
                        QStringLiteral("Betterino badge set to: %1")
                            .arg(collector.badge.title),
                        planRestricted);
                });
            cGrid->addWidget(tile, cRow, cCol);
            ++shownCollectors;
            if (++cCol >= gridColumns)
            {
                cCol = 0;
                ++cRow;
            }
        }
        if (shownCollectors == 0 && !needle.isEmpty())
        {
            cGridWidget->deleteLater();
            this->contentLayout_->addWidget(makeEmptyListLabel(
                QStringLiteral("No matching collector badges."),
                this->contentWidget_));
        }
        else
        {
            this->contentLayout_->addWidget(cGridWidget);
        }
    }

    // Section 4: Collector frames
    if (!this->betterinoFrames_.isEmpty())
    {
        addSectionTitle(QStringLiteral("Collector frames"));
        if (nothingSelected)
        {
            this->contentLayout_->addWidget(makeEmptyListLabel(
                QStringLiteral("Select a badge first to apply a frame."),
                this->contentWidget_));
        }

        const auto selectFrame = [this, planRestricted, makeUserBadgePayload,
                                  makeCollectorPayload](int frameId,
                                                        const QString &name) {
            const bool frameNeedsPlan = frameId > 0 && planRestricted;
            if (this->betterinoSelectedType_ == QStringLiteral("user_badge"))
            {
                const auto found = std::ranges::find(
                    this->betterinoBadges_, this->betterinoSelectedId_,
                    &BetterinoOwnedBadge::id);
                const bool spin = found != this->betterinoBadges_.end() &&
                                  found->t6Unlocked &&
                                  this->betterinoSelectedT6_;
                const bool badgeNeedsPlan =
                    planRestricted && found != this->betterinoBadges_.end() &&
                    !found->wearAlways;
                this->selectBetterino(
                    makeUserBadgePayload(this->betterinoSelectedId_,
                                         this->betterinoSelectedTomoe_, spin,
                                         frameId),
                    frameId > 0
                        ? QStringLiteral("Betterino frame set to: %1").arg(name)
                        : QStringLiteral("Betterino frame removed."),
                    frameNeedsPlan || badgeNeedsPlan);
            }
            else if (this->betterinoSelectedType_ ==
                     QStringLiteral("collector_badge"))
            {
                this->selectBetterino(
                    makeCollectorPayload(this->betterinoSelectedId_, frameId),
                    frameId > 0
                        ? QStringLiteral("Betterino frame set to: %1").arg(name)
                        : QStringLiteral("Betterino frame removed."),
                    planRestricted);
            }
        };

        auto *fGridWidget = new QWidget(this->contentWidget_);
        auto *fGrid = new QGridLayout(fGridWidget);
        fGrid->setContentsMargins(0, 0, 0, 0);
        fGrid->setSpacing(BADGE_GRID_SPACING);
        int fRow = 0;
        int fCol = 0;
        const auto nextFrameCell = [&] {
            if (++fCol >= gridColumns)
            {
                fCol = 0;
                ++fRow;
            }
        };

        auto *noFrameTile = new NoBadgeTileButton(fGridWidget);
        noFrameTile->setToolTip(QStringLiteral("No frame"));
        noFrameTile->setEnabled(!this->actionInFlight_ && !nothingSelected);
        noFrameTile->setSelected(this->betterinoSelectedFrameId_ == 0);
        QObject::connect(noFrameTile, &QPushButton::clicked, this,
                         [selectFrame] {
                             selectFrame(0, {});
                         });
        fGrid->addWidget(noFrameTile, fRow, fCol);
        nextFrameCell();

        for (const auto &frame : std::as_const(this->betterinoFrames_))
        {
            auto *tile = new BadgeTileButton(frame.badge, fGridWidget);
            if (planRestricted)
            {
                tile->setToolTip(QStringLiteral("%1 (Requires Betterino+)")
                                     .arg(frame.badge.title));
            }
            tile->setSelected(this->betterinoSelectedFrameId_ == frame.id);
            tile->setEnabled(!this->actionInFlight_ && !nothingSelected);
            QObject::connect(tile, &QPushButton::clicked, this,
                             [selectFrame, frame] {
                                 selectFrame(frame.id, frame.badge.title);
                             });
            fGrid->addWidget(tile, fRow, fCol);
            nextFrameCell();
        }
        this->contentLayout_->addWidget(fGridWidget);
    }
}

namespace {

QString pickCyexGraphQlImageUrl(const QJsonObject &imageObj, int targetScale)
{
    auto host = imageObj.value(QStringLiteral("host")).toString().trimmed();
    while (host.endsWith(u'/'))
    {
        host.chop(1);
    }
    if (host.isEmpty())
    {
        return {};
    }

    const auto files = imageObj.value(QStringLiteral("files")).toArray();
    auto findBest = [&](bool allowStatic) -> QString {
        QString bestUrl;
        int bestScale = -1;
        QString fallbackUrl;
        int fallbackScale = 999;

        for (const auto &val : files)
        {
            if (!val.isObject())
            {
                continue;
            }
            const auto f = val.toObject();
            const auto name = f.value(QStringLiteral("name")).toString().trimmed();
            if (!name.endsWith(QStringLiteral(".webp"), Qt::CaseInsensitive) ||
                name.contains(u".."))
            {
                continue;
            }
            if (!allowStatic && f.value(QStringLiteral("isStatic")).toBool())
            {
                continue;
            }
            int scale = 0;
            if (name.startsWith(QStringLiteral("1x")))
            {
                scale = 1;
            }
            else if (name.startsWith(QStringLiteral("2x")))
            {
                scale = 2;
            }
            else if (name.startsWith(QStringLiteral("4x")))
            {
                scale = 4;
            }
            else
            {
                const int w = f.value(QStringLiteral("width")).toInt();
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
            const auto url = host + u'/' + name;
            if (scale <= targetScale && scale > bestScale)
            {
                bestScale = scale;
                bestUrl = url;
            }
            if (scale < fallbackScale)
            {
                fallbackScale = scale;
                fallbackUrl = url;
            }
        }
        return bestUrl.isEmpty() ? fallbackUrl : bestUrl;
    };

    auto url = findBest(false);
    if (url.isEmpty())
    {
        url = findBest(true);
    }
    return url;
}

QString pickDeckGraphQlSizeUrl(const QJsonArray &images, int targetSize)
{
    QString bestUrl;
    int bestDiff = 999999;
    for (const auto &val : images)
    {
        if (!val.isObject())
        {
            continue;
        }
        const auto obj = val.toObject();
        const auto url = obj.value(QStringLiteral("url")).toString().trimmed();
        if (url.isEmpty())
        {
            continue;
        }
        const int size = obj.value(QStringLiteral("size")).toInt(18);
        const int diff = std::abs(size - targetSize);
        if (diff < bestDiff)
        {
            bestDiff = diff;
            bestUrl = url;
        }
    }
    return bestUrl;
}

struct ParsedCyexCredential {
    QString token;
    bool preferCookie = false;
    bool isDevApiKey = false;
};

ParsedCyexCredential parseCyexCredential(const QString &raw)
{
    ParsedCyexCredential out;
    auto value = raw.trimmed();
    if (value.isEmpty() || value.contains(u'\n') || value.contains(u'\r'))
    {
        return out;
    }

    auto stripMatchingQuotes = [](QString &s) {
        while (s.size() >= 2 &&
               ((s.front() == u'"' && s.back() == u'"') ||
                (s.front() == u'\'' && s.back() == u'\'')))
        {
            s = s.mid(1, s.size() - 2).trimmed();
        }
    };

    stripMatchingQuotes(value);

    if (value.startsWith(CYEX_COOKIE_PREFIX))
    {
        out.preferCookie = true;
        value = value.mid(CYEX_COOKIE_PREFIX.size()).trimmed();
        stripMatchingQuotes(value);
    }

    if (value.startsWith(QStringLiteral("Cookie:"), Qt::CaseInsensitive))
    {
        out.preferCookie = true;
        value = value.mid(7).trimmed();
    }
    else if (value.startsWith(QStringLiteral("Authorization:"),
                              Qt::CaseInsensitive))
    {
        value = value.mid(14).trimmed();
    }

    if (value.startsWith(QStringLiteral("Bearer "), Qt::CaseInsensitive))
    {
        value = value.mid(7).trimmed();
        stripMatchingQuotes(value);
    }

    const auto sessionIdx =
        value.indexOf(QStringLiteral("cyex_tv_session="), 0,
                      Qt::CaseInsensitive);
    if (sessionIdx >= 0)
    {
        out.preferCookie = true;
        value = sanitizeCookieValue(value.mid(sessionIdx),
                                    QStringLiteral("cyex_tv_session"));
    }
    else
    {
        stripMatchingQuotes(value);
    }

    if (value.isEmpty() ||
        value.compare(QStringLiteral("undefined"), Qt::CaseInsensitive) == 0 ||
        value.compare(QStringLiteral("null"), Qt::CaseInsensitive) == 0 ||
        value.compare(QStringLiteral("[object Promise]"),
                      Qt::CaseInsensitive) == 0)
    {
        return {};
    }

    if (value.startsWith(QStringLiteral("cyex_live_"), Qt::CaseInsensitive))
    {
        out.isDevApiKey = true;
        out.token = value;
        return out;
    }

    out.token = value;
    return out;
}

}  // namespace

void TwitchBadgePickerDialog::cyexRequestWithToken(
    const QString &token, bool useCookie, bool allowAuthFallback,
    const QString &query, const QJsonObject &variables,
    const std::function<void(const QJsonObject &data, bool usedCookie)> &onData,
    const std::function<void(const QString &error)> &onError)
{
    const QPointer<TwitchBadgePickerDialog> self = this;
    auto req = NetworkRequest(QUrl(QString::fromLatin1(CYEX_GQL_URL)),
                              NetworkRequestType::Post)
                   .json(QJsonObject{
                       {QStringLiteral("query"), query},
                       {QStringLiteral("variables"), variables},
                   })
                   .timeout(15000)
                   .attribute(QNetworkRequest::CookieLoadControlAttribute,
                              QNetworkRequest::Manual)
                   .attribute(QNetworkRequest::CookieSaveControlAttribute,
                              QNetworkRequest::Manual);

    if (useCookie)
    {
        req = std::move(req)
                  .header("Cookie", "cyex_tv_session=" + token.toUtf8())
                  .header("Origin", CYEX_SITE_URL);
    }
    else
    {
        req = std::move(req).header("Authorization",
                                    "Bearer " + token.toUtf8());
    }

    const auto expiredMsg = QStringLiteral(
        "Your cyex.tv login expired or was rejected. Connect it again with "
        "your cyex_tv_session cookie or personal API token.");

    std::move(req)
        .onSuccess([self, token, useCookie, allowAuthFallback, query, variables,
                    onData, onError, expiredMsg](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            const auto root = result.parseJson();
            const auto errors = root.value(QStringLiteral("errors")).toArray();
            if (!errors.isEmpty())
            {
                const auto first = errors.first().toObject();
                const auto code = first.value(QStringLiteral("extensions"))
                                      .toObject()
                                      .value(QStringLiteral("code"))
                                      .toString();
                if (code == QStringLiteral("signed_out"))
                {
                    if (allowAuthFallback)
                    {
                        self->cyexRequestWithToken(token, !useCookie, false,
                                                   query, variables, onData,
                                                   onError);
                        return;
                    }
                    onError(expiredMsg);
                    return;
                }
                const auto msg =
                    first.value(QStringLiteral("message")).toString().trimmed();
                onError(msg.isEmpty() ? QStringLiteral("cyex.tv request failed.")
                                      : msg);
                return;
            }
            onData(root.value(QStringLiteral("data")).toObject(), useCookie);
        })
        .onError([self, token, useCookie, allowAuthFallback, query, variables,
                  onData, onError, expiredMsg](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            if (result.status() == 401)
            {
                if (allowAuthFallback)
                {
                    self->cyexRequestWithToken(token, !useCookie, false, query,
                                               variables, onData, onError);
                    return;
                }
                onError(expiredMsg);
                return;
            }
            const auto root = result.parseJson();
            const auto errors = root.value(QStringLiteral("errors")).toArray();
            if (!errors.isEmpty())
            {
                const auto msg = errors.first()
                                     .toObject()
                                     .value(QStringLiteral("message"))
                                     .toString()
                                     .trimmed();
                if (!msg.isEmpty())
                {
                    onError(msg);
                    return;
                }
            }
            const auto topMsg =
                root.value(QStringLiteral("message")).toString().trimmed();
            if (!topMsg.isEmpty())
            {
                onError(topMsg);
                return;
            }
            onError(result.formatError());
        })
        .execute();
}

void TwitchBadgePickerDialog::cyexRequest(
    const QString &query, const QJsonObject &variables,
    const std::function<void(const QJsonObject &data)> &onData,
    const std::function<void(const QString &error)> &onError)
{
    const auto parsed = parseCyexCredential(this->cyexToken_);
    if (parsed.isDevApiKey)
    {
        onError(QStringLiteral(
            "Developer API keys (cyex_live_...) are read-only. Disconnect and "
            "connect with your cyex_tv_session cookie or personal API token "
            "instead."));
        return;
    }
    if (parsed.token.isEmpty())
    {
        onError(QStringLiteral(
            "Your cyex.tv login is invalid. Disconnect and connect it again."));
        return;
    }

    const QPointer<TwitchBadgePickerDialog> self = this;
    this->cyexRequestWithToken(
        parsed.token, parsed.preferCookie, true, query, variables,
        [self, token = parsed.token, onData](const QJsonObject &data,
                                             bool usedCookie) {
            if (!self)
            {
                return;
            }
            const auto canonical =
                usedCookie ? (CYEX_COOKIE_PREFIX.toString() + token) : token;
            if (self->cyexToken_ != canonical)
            {
                self->cyexToken_ = canonical;
                const auto account =
                    getApp()->getAccounts()->twitch.getCurrent();
                if (account && !account->isAnon())
                {
                    Credentials::instance().set(
                        QString::fromLatin1(CYEX_CREDENTIAL_PROVIDER),
                        account->getUserId(), canonical);
                }
            }
            onData(data);
        },
        onError);
}

void TwitchBadgePickerDialog::ensureCyexTokenLoaded(
    const std::function<void()> &onReady)
{
    if (this->cyexTokenRead_)
    {
        onReady();
        return;
    }

    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (!account || account->isAnon())
    {
        this->setStatus(QStringLiteral("Log in with Twitch to connect cyex.tv."),
                        true);
        this->rebuildContent();
        return;
    }

    this->cyexTvLoading_ =
        (this->view_ == View::CyexTv || this->view_ == View::CyexPaint);
    this->cyexDeckLoading_ = (this->view_ == View::CyexDeck);
    this->setStatus(QStringLiteral("Loading cyex.tv..."));
    this->rebuildContent();

    const QPointer<TwitchBadgePickerDialog> self = this;
    Credentials::instance().get(
        QString::fromLatin1(CYEX_CREDENTIAL_PROVIDER), account->getUserId(),
        this, [self, onReady](const QString &cred) {
            if (!self)
            {
                return;
            }
            self->cyexTokenRead_ = true;
            self->cyexToken_ = cred;
            self->cyexTvLoading_ = false;
            self->cyexDeckLoading_ = false;
            self->setStatus({});
            onReady();
        });
}

void TwitchBadgePickerDialog::connectCyex()
{
    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (!account || account->isAnon())
    {
        this->setStatus(QStringLiteral("Log in with Twitch to connect cyex.tv."),
                        true);
        this->rebuildContent();
        return;
    }

    const QPointer<TwitchBadgePickerDialog> self = this;
    const auto pasted = this->askForToken(
        QStringLiteral("cyex.tv"),
        QStringLiteral("copy(await cyextv.token())"),
        QString::fromLatin1(CYEX_ACCOUNT_SETTINGS_URL),
        QStringLiteral(
            "Option 1 (recommended, lasts 30 days):\n"
            "1. Open cyex.tv and sign in with Twitch.\n"
            "2. Open DevTools (F12) -> Application/Storage -> Cookies -> "
            "https://cyex.tv.\n"
            "3. Copy the value of \"cyex_tv_session\" and paste it below (no "
            "prefix needed).\n\n"
            "Option 2 (lasts 3 days):\n"
            "1. Click \"Copy command and open cyex.tv\" (opens Settings -> "
            "Account).\n"
            "2. Copy your personal API token there, or run "
            "copy(await cyextv.token()) in the browser console (F12).\n"
            "   (Do not use read-only cyex_live_... developer API keys.)\n\n"
            "It stays on this device and works for both Cyex TV and Cyex "
            "Deck."),
        QStringLiteral("cyex_tv_session cookie or personal API token"));
    if (!self || !pasted)
    {
        return;
    }

    const auto parsed = parseCyexCredential(*pasted);
    if (parsed.isDevApiKey)
    {
        this->setStatus(
            QStringLiteral(
                "Developer API keys (cyex_live_...) are read-only. Paste your "
                "cyex_tv_session cookie or personal API token instead."),
            true);
        this->rebuildContent();
        return;
    }
    if (parsed.token.isEmpty())
    {
        this->setStatus(
            QStringLiteral("Paste a valid cyex_tv_session cookie or personal "
                           "cyex.tv API token."),
            true);
        this->rebuildContent();
        return;
    }

    const auto userId = account->getUserId();
    this->cyexTvLoading_ =
        (this->view_ == View::CyexTv || this->view_ == View::CyexPaint);
    this->cyexDeckLoading_ = (this->view_ == View::CyexDeck);
    this->setStatus(QStringLiteral("Verifying cyex.tv login..."));
    this->rebuildContent();

    this->cyexRequestWithToken(
        parsed.token, parsed.preferCookie, true,
        QStringLiteral("query VerifyCyex { me { id } }"), {},
        [self, userId, token = parsed.token](const QJsonObject &data,
                                             bool usedCookie) {
            if (!self)
            {
                return;
            }
            const auto meId = data.value(QStringLiteral("me"))
                                  .toObject()
                                  .value(QStringLiteral("id"))
                                  .toString()
                                  .trimmed();
            if (meId.isEmpty())
            {
                self->cyexTvLoading_ = false;
                self->cyexDeckLoading_ = false;
                self->setStatus(
                    QStringLiteral("Could not connect cyex.tv: Unexpected "
                                   "empty account response."),
                    true);
                self->rebuildContent();
                return;
            }
            const auto canonical =
                usedCookie ? (CYEX_COOKIE_PREFIX.toString() + token) : token;
            self->cyexTvLoading_ = false;
            self->cyexDeckLoading_ = false;
            self->cyexToken_ = canonical;
            self->cyexTokenRead_ = true;
            self->cyexTvLoaded_ = false;
            self->cyexDeckLoaded_ = false;
            Credentials::instance().set(
                QString::fromLatin1(CYEX_CREDENTIAL_PROVIDER), userId,
                canonical);
            self->setStatus({});
            if (self->view_ == View::CyexDeck)
            {
                self->loadCyexDeck(true);
            }
            else
            {
                self->loadCyexTv(true);
            }
        },
        [self](const QString &error) {
            if (!self)
            {
                return;
            }
            self->cyexTvLoading_ = false;
            self->cyexDeckLoading_ = false;
            self->setStatus(
                QStringLiteral("Could not connect cyex.tv: %1").arg(error),
                true);
            self->rebuildContent();
        });
}

void TwitchBadgePickerDialog::disconnectCyex()
{
    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (account && !account->isAnon())
    {
        Credentials::instance().erase(
            QString::fromLatin1(CYEX_CREDENTIAL_PROVIDER),
            account->getUserId());
    }
    this->cyexToken_.clear();
    this->cyexTvLoaded_ = false;
    this->cyexTvBadges_.clear();
    this->cyexTvSelected_.clear();
    this->cyexTvPaints_.clear();
    this->cyexTvPaintSelected_.clear();
    this->cyexDeckLoaded_ = false;
    this->cyexDeckBadges_.clear();
    this->cyexDeckSelected_.clear();
    this->cyexDeckPlus_ = {};
    this->setStatus({});
    this->rebuildContent();
}

void TwitchBadgePickerDialog::loadCyexTv(bool force)
{
    if (this->cyexTvLoading_ || (this->cyexTvLoaded_ && !force))
    {
        return;
    }

    if (!this->cyexTokenRead_)
    {
        const QPointer<TwitchBadgePickerDialog> self = this;
        this->ensureCyexTokenLoaded([self] {
            if (self)
            {
                self->loadCyexTv(true);
            }
        });
        return;
    }

    if (this->cyexToken_.isEmpty())
    {
        this->rebuildContent();
        return;
    }

    this->cyexTvLoading_ = true;
    this->setStatus(QStringLiteral("Loading cyex.tv badges..."));
    this->rebuildContent();

    const QPointer<TwitchBadgePickerDialog> self = this;
    const auto query = QStringLiteral(
        "query MyCosmetics {"
        "  myCosmetics {"
        "    badges {"
        "      id name tooltip requiresSubscription"
        "      image { host animated files { name width height isStatic } }"
        "    }"
        "    paints {"
        "      id name kind angle repeat shape color requiresSubscription"
        "      stops { at color }"
        "      shadows { x y radius color }"
        "      image { host animated files { name width height isStatic } }"
        "    }"
        "    badgeId paintId subscribed lockedBadgeIds lockedPaintIds"
        "  }"
        "}");

    this->cyexRequest(
        query, {},
        [self](const QJsonObject &data) {
            if (!self)
            {
                return;
            }
            const auto mine = data.value(QStringLiteral("myCosmetics")).toObject();
            QSet<QString> lockedIds;
            for (const auto &v :
                 mine.value(QStringLiteral("lockedBadgeIds")).toArray())
            {
                lockedIds.insert(v.toString());
            }
            QSet<QString> lockedPaintIds;
            for (const auto &v :
                 mine.value(QStringLiteral("lockedPaintIds")).toArray())
            {
                lockedPaintIds.insert(v.toString());
            }

            self->cyexTvSelected_ =
                mine.value(QStringLiteral("badgeId")).toString().trimmed();
            self->cyexTvPaintSelected_ =
                mine.value(QStringLiteral("paintId")).toString().trimmed();
            self->cyexTvBadges_.clear();
            self->cyexTvPaints_.clear();

            for (const auto &val :
                 mine.value(QStringLiteral("badges")).toArray())
            {
                if (!val.isObject())
                {
                    continue;
                }
                const auto obj = val.toObject();
                const auto id = obj.value(QStringLiteral("id")).toString().trimmed();
                if (id.isEmpty())
                {
                    continue;
                }
                const auto imgObj = obj.value(QStringLiteral("image")).toObject();
                const auto img1 = pickCyexGraphQlImageUrl(imgObj, 1);
                if (img1.isEmpty())
                {
                    continue;
                }
                const auto img2 = pickCyexGraphQlImageUrl(imgObj, 2);
                const auto img4 = pickCyexGraphQlImageUrl(imgObj, 4);
                auto title = obj.value(QStringLiteral("name")).toString().trimmed();
                if (title.isEmpty())
                {
                    title =
                        obj.value(QStringLiteral("tooltip")).toString().trimmed();
                }
                if (title.isEmpty())
                {
                    title = id;
                }
                const bool locked = lockedIds.contains(id);
                self->cyexTvBadges_.push_back({
                    .id = id,
                    .badge = makeSimpleGqlBadge(id, title, img1, img2, img4),
                    .locked = locked,
                    .rawBadge = obj,
                });
            }

            QJsonObject selectedPaintRaw;
            for (const auto &val :
                 mine.value(QStringLiteral("paints")).toArray())
            {
                if (!val.isObject())
                {
                    continue;
                }
                const auto obj = val.toObject();
                const auto id =
                    obj.value(QStringLiteral("id")).toString().trimmed();
                if (id.isEmpty())
                {
                    continue;
                }
                auto name =
                    obj.value(QStringLiteral("name")).toString().trimmed();
                if (name.isEmpty())
                {
                    name = id;
                }
                if (id == self->cyexTvPaintSelected_)
                {
                    selectedPaintRaw = obj;
                }
                self->cyexTvPaints_.push_back({
                    .id = id,
                    .name = name,
                    .locked = lockedPaintIds.contains(id),
                    .rawPaint = obj,
                });
            }

            if (auto *provider = getApp()->getCyexTvBadges())
            {
                const auto account =
                    getApp()->getAccounts()->twitch.getCurrent();
                if (account && !account->isAnon())
                {
                    QJsonObject selectedRaw;
                    if (!self->cyexTvSelected_.isEmpty())
                    {
                        for (const auto &opt :
                             std::as_const(self->cyexTvBadges_))
                        {
                            if (opt.id == self->cyexTvSelected_)
                            {
                                selectedRaw = opt.rawBadge;
                                break;
                            }
                        }
                    }
                    provider->setUserBadge(
                        account->getUserId(),
                        self->cyexTvSelected_.isEmpty()
                            ? std::nullopt
                            : std::optional<QString>(self->cyexTvSelected_),
                        !selectedRaw.isEmpty()
                            ? CyexTvBadges::makeBadgeFromGraphQL(selectedRaw)
                            : nullptr);
                    provider->setUserPaint(
                        account->getUserId(), account->getUserName(),
                        self->cyexTvPaintSelected_.isEmpty()
                            ? std::nullopt
                            : std::optional<QString>(
                                  self->cyexTvPaintSelected_),
                        !selectedPaintRaw.isEmpty()
                            ? CyexTvBadges::makePaintFromGraphQL(
                                  selectedPaintRaw)
                            : nullptr);
                }
            }

            self->cyexTvLoading_ = false;
            self->cyexTvLoaded_ = true;
            if (self->view_ == View::CyexTv || self->view_ == View::CyexPaint)
            {
                self->setStatus({});
                self->rebuildContent();
                self->updatePreview();
            }
        },
        [self](const QString &error) {
            if (!self)
            {
                return;
            }
            self->cyexTvLoading_ = false;
            self->cyexTvLoaded_ = false;
            if (self->view_ == View::CyexTv || self->view_ == View::CyexPaint)
            {
                self->setStatus(
                    QStringLiteral("Could not load cyex.tv cosmetics: %1")
                        .arg(error),
                    true);
                self->rebuildContent();
            }
        });
}

void TwitchBadgePickerDialog::rebuildCyexTv()
{
    const bool connected = !this->cyexToken_.isEmpty();

    auto *headerRow = new QWidget(this->contentWidget_);
    auto *header = new QHBoxLayout(headerRow);
    header->setContentsMargins(0, 0, 0, 0);
    auto *texts = new QVBoxLayout();
    texts->setSpacing(0);
    auto *title = new QLabel(QStringLiteral("cyex.tv badges"),
                             this->contentWidget_);
    title->setObjectName("TwitchBadgePickerSectionLabel");
    texts->addWidget(title);
    auto *hint = new QLabel(
        connected
            ? QStringLiteral("Click a badge to wear it in chat (shares login "
                             "with Cyex Deck).")
            : QStringLiteral("Connect cyex.tv to choose your Cyex TV and Cyex "
                             "Deck badges."),
        this->contentWidget_);
    hint->setWordWrap(true);
    texts->addWidget(hint);
    header->addLayout(texts, 1);

    auto *connectButton =
        new QPushButton(connected ? "Disconnect" : "Connect", headerRow);
    connectButton->setCursor(Qt::PointingHandCursor);
    connectButton->setEnabled(!this->cyexTvLoading_ && !this->actionInFlight_);
    QObject::connect(connectButton, &QPushButton::clicked, this,
                     [this, connected] {
                         QTimer::singleShot(0, this, [this, connected] {
                             if (connected)
                             {
                                 this->disconnectCyex();
                             }
                             else
                             {
                                 this->connectCyex();
                             }
                         });
                     });
    header->addWidget(connectButton, 0, Qt::AlignTop);
    this->contentLayout_->addWidget(headerRow);

    if (!connected || this->cyexTvLoading_ || !this->cyexTvLoaded_)
    {
        return;
    }

    if (this->cyexTvBadges_.isEmpty())
    {
        this->contentLayout_->addWidget(makeEmptyListLabel(
            QStringLiteral("You don't have any cyex.tv badges yet."),
            this->contentWidget_));
        return;
    }

    const auto needle = this->searchQuery_.trimmed();
    const int gridColumns = this->badgeGridColumns();
    auto *gridWidget = new QWidget(this->contentWidget_);
    auto *grid = new QGridLayout(gridWidget);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(BADGE_GRID_SPACING);

    int row = 0;
    int col = 0;
    const auto next = [&] {
        if (++col >= gridColumns)
        {
            col = 0;
            ++row;
        }
    };

    if (needle.isEmpty())
    {
        auto *noBadgeTile = new NoBadgeTileButton(gridWidget);
        noBadgeTile->setToolTip(QStringLiteral("No cyex.tv badge"));
        noBadgeTile->setEnabled(!this->actionInFlight_);
        noBadgeTile->setSelected(this->cyexTvSelected_.isEmpty());
        QObject::connect(noBadgeTile, &QPushButton::clicked, this, [this] {
            this->selectCyexTv({}, QStringLiteral("none"), {});
        });
        grid->addWidget(noBadgeTile, row, col);
        next();
    }

    int shown = 0;
    for (const auto &opt : std::as_const(this->cyexTvBadges_))
    {
        if (!badgeMatchesSearch(opt.badge, needle))
        {
            continue;
        }
        auto *tile = new BadgeTileButton(opt.badge, gridWidget);
        if (opt.locked)
        {
            tile->setToolTip(
                QStringLiteral("%1 (Requires cyex.tv subscription)")
                    .arg(opt.badge.title));
        }
        tile->setSelected(this->cyexTvSelected_ == opt.id);
        tile->setEnabled(!this->actionInFlight_ && !opt.locked);
        QObject::connect(tile, &QPushButton::clicked, this, [this, opt] {
            this->selectCyexTv(opt.id, opt.badge.title, opt.rawBadge);
        });
        grid->addWidget(tile, row, col);
        ++shown;
        next();
    }

    if (shown == 0 && !needle.isEmpty())
    {
        gridWidget->deleteLater();
        this->contentLayout_->addWidget(makeEmptyListLabel(
            QStringLiteral("No matching badges."), this->contentWidget_));
        return;
    }

    this->contentLayout_->addWidget(gridWidget);
}

void TwitchBadgePickerDialog::selectCyexTv(const QString &badgeId,
                                           const QString &title,
                                           const QJsonObject &rawBadge)
{
    if (this->actionInFlight_)
    {
        return;
    }
    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (!account || account->isAnon())
    {
        return;
    }

    const auto userId = account->getUserId();
    const auto prev = this->cyexTvSelected_;
    QJsonObject prevRawBadge;
    if (!prev.isEmpty())
    {
        for (const auto &opt : std::as_const(this->cyexTvBadges_))
        {
            if (opt.id == prev)
            {
                prevRawBadge = opt.rawBadge;
                break;
            }
        }
    }

    this->cyexTvSelected_ = badgeId;
    if (auto *provider = getApp()->getCyexTvBadges())
    {
        provider->setUserBadge(
            userId,
            badgeId.isEmpty() ? std::nullopt : std::optional<QString>(badgeId),
            !rawBadge.isEmpty() ? CyexTvBadges::makeBadgeFromGraphQL(rawBadge)
                                : nullptr);
    }
    this->actionInFlight_ = true;
    this->setStatus(QStringLiteral("Updating cyex.tv badge..."));
    this->rebuildContent();
    this->updatePreview();

    const QPointer<TwitchBadgePickerDialog> self = this;
    const auto mutation = QStringLiteral(
        "mutation SelectBadge($badgeId: String) {"
        "  selectCosmetics(badgeId: $badgeId) { badgeId }"
        "}");
    const QJsonObject vars{
        {QStringLiteral("badgeId"),
         badgeId.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(badgeId)},
    };

    this->cyexRequest(
        mutation, vars,
        [self, userId, badgeId, title, rawBadge](const QJsonObject &data) {
            if (!self)
            {
                return;
            }
            const auto selectedId =
                data.value(QStringLiteral("selectCosmetics"))
                    .toObject()
                    .value(QStringLiteral("badgeId"))
                    .toString()
                    .trimmed();
            self->cyexTvSelected_ = selectedId;
            if (auto *provider = getApp()->getCyexTvBadges())
            {
                provider->setUserBadge(
                    userId,
                    selectedId.isEmpty() ? std::nullopt
                                         : std::optional<QString>(selectedId),
                    (selectedId == badgeId && !rawBadge.isEmpty())
                        ? CyexTvBadges::makeBadgeFromGraphQL(rawBadge)
                        : nullptr);
            }
            self->actionInFlight_ = false;
            self->setStatus({});
            if (self->channel_ != nullptr)
            {
                self->channel_->addSystemMessage(
                    selectedId.isEmpty()
                        ? QStringLiteral("cyex.tv badge hidden.")
                        : QStringLiteral("cyex.tv badge set to: %1")
                              .arg(title));
            }
            self->rebuildContent();
            self->updatePreview();
        },
        [self, userId, prev, prevRawBadge](const QString &error) {
            if (!self)
            {
                return;
            }
            self->actionInFlight_ = false;
            self->cyexTvSelected_ = prev;
            if (auto *provider = getApp()->getCyexTvBadges())
            {
                provider->setUserBadge(
                    userId,
                    prev.isEmpty() ? std::nullopt
                                   : std::optional<QString>(prev),
                    !prevRawBadge.isEmpty()
                        ? CyexTvBadges::makeBadgeFromGraphQL(prevRawBadge)
                        : nullptr);
            }
            self->setStatus(
                QStringLiteral("Could not change cyex.tv badge: %1").arg(error),
                true);
            self->rebuildContent();
            self->updatePreview();
        });
}

void TwitchBadgePickerDialog::rebuildCyexPaint()
{
    const bool connected = !this->cyexToken_.isEmpty();

    auto *headerRow = new QWidget(this->contentWidget_);
    auto *header = new QHBoxLayout(headerRow);
    header->setContentsMargins(0, 0, 0, 0);
    auto *texts = new QVBoxLayout();
    texts->setSpacing(0);
    auto *title =
        new QLabel(QStringLiteral("cyex.tv paints"), this->contentWidget_);
    title->setObjectName("TwitchBadgePickerSectionLabel");
    texts->addWidget(title);
    auto *hint = new QLabel(
        connected
            ? QStringLiteral("Click a paint to wear it in chat (shares login "
                             "with Cyex TV and Cyex Deck). Tip: set Settings "
                             "-> Advanced -> Username paints to \"cyex.tv\" "
                             "to prioritize cyex.tv paints.")
            : QStringLiteral("Connect cyex.tv to choose your Cyex TV paint, "
                             "badge, and Cyex Deck badge."),
        this->contentWidget_);
    hint->setWordWrap(true);
    texts->addWidget(hint);
    header->addLayout(texts, 1);

    auto *connectButton =
        new QPushButton(connected ? "Disconnect" : "Connect", headerRow);
    connectButton->setCursor(Qt::PointingHandCursor);
    connectButton->setEnabled(!this->cyexTvLoading_ && !this->actionInFlight_);
    QObject::connect(connectButton, &QPushButton::clicked, this,
                     [this, connected] {
                         QTimer::singleShot(0, this, [this, connected] {
                             if (connected)
                             {
                                 this->disconnectCyex();
                             }
                             else
                             {
                                 this->connectCyex();
                             }
                         });
                     });
    header->addWidget(connectButton, 0, Qt::AlignTop);
    this->contentLayout_->addWidget(headerRow);

    if (!connected || this->cyexTvLoading_ || !this->cyexTvLoaded_)
    {
        return;
    }

    if (this->cyexTvPaints_.isEmpty())
    {
        this->contentLayout_->addWidget(makeEmptyListLabel(
            QStringLiteral("You don't have any cyex.tv paints yet."),
            this->contentWidget_));
        return;
    }

    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    const QString userName =
        (account && !account->isAnon()) ? account->getUserName()
                                        : QStringLiteral("Preview");
    const QColor userColor =
        (account && !account->isAnon() && account->color().isValid())
            ? account->color()
            : getApp()->getThemes()->window.text;

    const auto needle = this->searchQuery_.trimmed();
    constexpr int gridColumns = 2;
    auto *gridWidget = new QWidget(this->contentWidget_);
    auto *grid = new QGridLayout(gridWidget);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(BADGE_GRID_SPACING);

    int row = 0;
    int col = 0;
    const auto next = [&] {
        if (++col >= gridColumns)
        {
            col = 0;
            ++row;
        }
    };

    if (needle.isEmpty())
    {
        auto *noneTile = new PaintTileButton(
            {}, QStringLiteral("No paint"), userName, userColor, gridWidget);
        noneTile->setToolTip(QStringLiteral("No cyex.tv paint"));
        noneTile->setSelected(this->cyexTvPaintSelected_.isEmpty());
        noneTile->setEnabled(!this->actionInFlight_);
        QObject::connect(noneTile, &QPushButton::clicked, this, [this] {
            this->selectCyexPaint({}, QStringLiteral("none"), {});
        });
        grid->addWidget(noneTile, row, col);
        next();
    }

    int shown = 0;
    for (const auto &opt : std::as_const(this->cyexTvPaints_))
    {
        if (!needle.isEmpty() &&
            !opt.name.contains(needle, Qt::CaseInsensitive) &&
            !opt.id.contains(needle, Qt::CaseInsensitive))
        {
            continue;
        }
        auto paintObj = CyexTvBadges::makePaintFromGraphQL(opt.rawPaint);
        auto *tile = new PaintTileButton(opt.id, opt.name, userName, userColor,
                                         gridWidget, false, paintObj);
        if (opt.locked)
        {
            tile->setToolTip(
                QStringLiteral("%1 (Requires cyex.tv subscription)")
                    .arg(opt.name));
        }
        tile->setSelected(this->cyexTvPaintSelected_ == opt.id);
        tile->setEnabled(!this->actionInFlight_ && !opt.locked);
        QObject::connect(tile, &QPushButton::clicked, this, [this, opt] {
            this->selectCyexPaint(opt.id, opt.name, opt.rawPaint);
        });
        grid->addWidget(tile, row, col);
        ++shown;
        next();
    }

    if (shown == 0 && !needle.isEmpty())
    {
        gridWidget->deleteLater();
        this->contentLayout_->addWidget(makeEmptyListLabel(
            QStringLiteral("No matching paints."), this->contentWidget_));
        return;
    }

    this->contentLayout_->addWidget(gridWidget);
}

void TwitchBadgePickerDialog::selectCyexPaint(const QString &paintId,
                                              const QString &name,
                                              const QJsonObject &rawPaint)
{
    if (this->actionInFlight_)
    {
        return;
    }
    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (!account || account->isAnon())
    {
        return;
    }

    const auto userId = account->getUserId();
    const auto loginName = account->getUserName();
    const auto prev = this->cyexTvPaintSelected_;
    QJsonObject prevRaw;
    if (!prev.isEmpty())
    {
        for (const auto &opt : std::as_const(this->cyexTvPaints_))
        {
            if (opt.id == prev)
            {
                prevRaw = opt.rawPaint;
                break;
            }
        }
    }

    this->cyexTvPaintSelected_ = paintId;
    if (auto *provider = getApp()->getCyexTvBadges())
    {
        provider->setUserPaint(
            userId, loginName,
            paintId.isEmpty() ? std::nullopt : std::optional<QString>(paintId),
            !rawPaint.isEmpty() ? CyexTvBadges::makePaintFromGraphQL(rawPaint)
                                : nullptr);
    }
    this->actionInFlight_ = true;
    this->setStatus(QStringLiteral("Updating cyex.tv paint..."));
    this->rebuildContent();
    this->updatePreview();

    const QPointer<TwitchBadgePickerDialog> self = this;
    const auto mutation = QStringLiteral(
        "mutation SelectPaint($paintId: String) {"
        "  selectCosmetics(paintId: $paintId) { paintId }"
        "}");
    const QJsonObject vars{
        {QStringLiteral("paintId"),
         paintId.isEmpty() ? QJsonValue(QJsonValue::Null)
                           : QJsonValue(paintId)},
    };

    this->cyexRequest(
        mutation, vars,
        [self, userId, loginName, paintId, name,
         rawPaint](const QJsonObject &data) {
            if (!self)
            {
                return;
            }
            const auto selectedId =
                data.value(QStringLiteral("selectCosmetics"))
                    .toObject()
                    .value(QStringLiteral("paintId"))
                    .toString()
                    .trimmed();
            self->cyexTvPaintSelected_ = selectedId;
            if (auto *provider = getApp()->getCyexTvBadges())
            {
                provider->setUserPaint(
                    userId, loginName,
                    selectedId.isEmpty() ? std::nullopt
                                         : std::optional<QString>(selectedId),
                    (selectedId == paintId && !rawPaint.isEmpty())
                        ? CyexTvBadges::makePaintFromGraphQL(rawPaint)
                        : nullptr);
            }
            self->actionInFlight_ = false;
            self->setStatus({});
            if (self->channel_ != nullptr)
            {
                self->channel_->addSystemMessage(
                    selectedId.isEmpty()
                        ? QStringLiteral("cyex.tv paint hidden.")
                        : QStringLiteral("cyex.tv paint set to: %1").arg(name));
            }
            self->rebuildContent();
            self->updatePreview();
        },
        [self, userId, loginName, prev, prevRaw](const QString &error) {
            if (!self)
            {
                return;
            }
            self->actionInFlight_ = false;
            self->cyexTvPaintSelected_ = prev;
            if (auto *provider = getApp()->getCyexTvBadges())
            {
                provider->setUserPaint(
                    userId, loginName,
                    prev.isEmpty() ? std::nullopt
                                   : std::optional<QString>(prev),
                    !prevRaw.isEmpty()
                        ? CyexTvBadges::makePaintFromGraphQL(prevRaw)
                        : nullptr);
            }
            self->setStatus(
                QStringLiteral("Could not change cyex.tv paint: %1").arg(error),
                true);
            self->rebuildContent();
            self->updatePreview();
        });
}

void TwitchBadgePickerDialog::applyCyexDeckData(const QJsonObject &deckObj,
                                                const QString &twitchUserId)
{
    this->cyexDeckAvailable_ =
        deckObj.value(QStringLiteral("available")).toBool(true);
    this->cyexDeckSelected_ =
        deckObj.value(QStringLiteral("picked")).toString().trimmed();
    this->cyexDeckBadges_.clear();

    std::vector<EmotePtr> liveEmotes;
    for (const auto &val : deckObj.value(QStringLiteral("badges")).toArray())
    {
        if (!val.isObject())
        {
            continue;
        }
        const auto obj = val.toObject();
        const auto id = obj.value(QStringLiteral("id")).toString().trimmed();
        if (id.isEmpty())
        {
            continue;
        }
        auto imgs = obj.value(QStringLiteral("animatedImages")).toArray();
        if (imgs.isEmpty())
        {
            imgs = obj.value(QStringLiteral("images")).toArray();
        }
        const auto img1 = pickDeckGraphQlSizeUrl(imgs, 18);
        if (img1.isEmpty())
        {
            continue;
        }
        const auto img2 = pickDeckGraphQlSizeUrl(imgs, 36);
        const auto img4 = pickDeckGraphQlSizeUrl(imgs, 72);
        auto title = obj.value(QStringLiteral("title")).toString().trimmed();
        if (title.isEmpty())
        {
            title = id;
        }
        const int number = obj.value(QStringLiteral("number")).toInt();
        if (number > 0)
        {
            title += QStringLiteral(" #%1").arg(number);
        }

        if (id == this->cyexDeckSelected_)
        {
            if (auto emote = CyexDeckBadges::makeBadgeFromGraphQL(obj))
            {
                liveEmotes.push_back(std::move(emote));
            }
        }

        this->cyexDeckBadges_.push_back({
            .id = id,
            .badge = makeSimpleGqlBadge(id, title, img1, img2, img4),
            .rawBadge = obj,
        });
    }

    const auto plus = deckObj.value(QStringLiteral("plus")).toObject();
    this->cyexDeckPlus_ = plus;
    if (plus.value(QStringLiteral("active")).toBool() &&
        plus.value(QStringLiteral("shown")).toBool())
    {
        if (auto plusEmote = CyexDeckBadges::makePlusBadgeFromGraphQL(
                plus.value(QStringLiteral("live")).toArray()))
        {
            liveEmotes.push_back(std::move(plusEmote));
        }
    }

    if (auto *provider = getApp()->getCyexDeckBadges())
    {
        provider->setUserBadges(twitchUserId, std::move(liveEmotes));
    }
}

void TwitchBadgePickerDialog::loadCyexDeck(bool force)
{
    if (this->cyexDeckLoading_ || (this->cyexDeckLoaded_ && !force))
    {
        return;
    }

    if (!this->cyexTokenRead_)
    {
        const QPointer<TwitchBadgePickerDialog> self = this;
        this->ensureCyexTokenLoaded([self] {
            if (self)
            {
                self->loadCyexDeck(true);
            }
        });
        return;
    }

    if (this->cyexToken_.isEmpty())
    {
        this->rebuildContent();
        return;
    }

    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (!account || account->isAnon())
    {
        return;
    }

    this->cyexDeckLoading_ = true;
    this->setStatus(QStringLiteral("Loading cyex deck badges..."));
    this->rebuildContent();

    const QPointer<TwitchBadgePickerDialog> self = this;
    const auto userId = account->getUserId();
    const auto query = QStringLiteral(
        "query MyDeckCosmetics($twitchId: String) {"
        "  myDeckCosmetics(twitchId: $twitchId) {"
        "    available twitchId picked shown"
        "    badges {"
        "      id title number animated"
        "      images { size url }"
        "      animatedImages { size url }"
        "    }"
        "    plus { active shown live { size url } }"
        "  }"
        "}");

    this->cyexRequest(
        query, QJsonObject{{QStringLiteral("twitchId"), userId}},
        [self, userId](const QJsonObject &data) {
            if (!self)
            {
                return;
            }
            self->applyCyexDeckData(
                data.value(QStringLiteral("myDeckCosmetics")).toObject(),
                userId);
            self->cyexDeckLoading_ = false;
            self->cyexDeckLoaded_ = true;
            if (self->view_ == View::CyexDeck)
            {
                self->setStatus({});
                self->rebuildContent();
            }
        },
        [self](const QString &error) {
            if (!self)
            {
                return;
            }
            self->cyexDeckLoading_ = false;
            self->cyexDeckLoaded_ = false;
            if (self->view_ == View::CyexDeck)
            {
                self->setStatus(
                    QStringLiteral("Could not load cyex deck badges: %1")
                        .arg(error),
                    true);
                self->rebuildContent();
            }
        });
}

void TwitchBadgePickerDialog::rebuildCyexDeck()
{
    const bool connected = !this->cyexToken_.isEmpty();

    auto *headerRow = new QWidget(this->contentWidget_);
    auto *header = new QHBoxLayout(headerRow);
    header->setContentsMargins(0, 0, 0, 0);
    auto *texts = new QVBoxLayout();
    texts->setSpacing(0);
    auto *title = new QLabel(QStringLiteral("cyex deck badges"),
                             this->contentWidget_);
    title->setObjectName("TwitchBadgePickerSectionLabel");
    texts->addWidget(title);
    auto *hint = new QLabel(
        connected
            ? QStringLiteral("Click a badge to wear it in chat (shares login "
                             "with Cyex TV).")
            : QStringLiteral("Connect cyex.tv to choose your Cyex Deck and Cyex "
                             "TV badges."),
        this->contentWidget_);
    hint->setWordWrap(true);
    texts->addWidget(hint);
    header->addLayout(texts, 1);

    auto *connectButton =
        new QPushButton(connected ? "Disconnect" : "Connect", headerRow);
    connectButton->setCursor(Qt::PointingHandCursor);
    connectButton->setEnabled(!this->cyexDeckLoading_ && !this->actionInFlight_);
    QObject::connect(connectButton, &QPushButton::clicked, this,
                     [this, connected] {
                         QTimer::singleShot(0, this, [this, connected] {
                             if (connected)
                             {
                                 this->disconnectCyex();
                             }
                             else
                             {
                                 this->connectCyex();
                             }
                         });
                     });
    header->addWidget(connectButton, 0, Qt::AlignTop);
    this->contentLayout_->addWidget(headerRow);

    if (!connected || this->cyexDeckLoading_ || !this->cyexDeckLoaded_)
    {
        return;
    }

    if (!this->cyexDeckAvailable_)
    {
        this->contentLayout_->addWidget(makeEmptyListLabel(
            QStringLiteral("cyex deck badge selection is currently unavailable "
                           "on cyex.tv."),
            this->contentWidget_));
        return;
    }

    if (this->cyexDeckBadges_.isEmpty())
    {
        this->contentLayout_->addWidget(makeEmptyListLabel(
            QStringLiteral("You don't have any cyex deck badges yet."),
            this->contentWidget_));
        return;
    }

    const auto needle = this->searchQuery_.trimmed();
    const int gridColumns = this->badgeGridColumns();
    auto *gridWidget = new QWidget(this->contentWidget_);
    auto *grid = new QGridLayout(gridWidget);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(BADGE_GRID_SPACING);

    int row = 0;
    int col = 0;
    const auto next = [&] {
        if (++col >= gridColumns)
        {
            col = 0;
            ++row;
        }
    };

    if (needle.isEmpty())
    {
        auto *noBadgeTile = new NoBadgeTileButton(gridWidget);
        noBadgeTile->setToolTip(QStringLiteral("No cyex deck badge"));
        noBadgeTile->setEnabled(!this->actionInFlight_);
        noBadgeTile->setSelected(this->cyexDeckSelected_.isEmpty());
        QObject::connect(noBadgeTile, &QPushButton::clicked, this, [this] {
            this->selectCyexDeck({}, QStringLiteral("none"));
        });
        grid->addWidget(noBadgeTile, row, col);
        next();
    }

    int shown = 0;
    for (const auto &opt : std::as_const(this->cyexDeckBadges_))
    {
        if (!badgeMatchesSearch(opt.badge, needle))
        {
            continue;
        }
        auto *tile = new BadgeTileButton(opt.badge, gridWidget);
        tile->setSelected(this->cyexDeckSelected_ == opt.id);
        tile->setEnabled(!this->actionInFlight_);
        QObject::connect(tile, &QPushButton::clicked, this, [this, opt] {
            this->selectCyexDeck(opt.id, opt.badge.title);
        });
        grid->addWidget(tile, row, col);
        ++shown;
        next();
    }

    if (shown == 0 && !needle.isEmpty())
    {
        gridWidget->deleteLater();
        this->contentLayout_->addWidget(makeEmptyListLabel(
            QStringLiteral("No matching badges."), this->contentWidget_));
        return;
    }

    this->contentLayout_->addWidget(gridWidget);
}

void TwitchBadgePickerDialog::selectCyexDeck(const QString &badgeId,
                                             const QString &title)
{
    if (this->actionInFlight_)
    {
        return;
    }
    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (!account || account->isAnon())
    {
        return;
    }

    const auto userId = account->getUserId();
    const auto prev = this->cyexDeckSelected_;
    std::vector<EmotePtr> prevBadges;
    if (auto *provider = getApp()->getCyexDeckBadges())
    {
        prevBadges = provider->getBadges(userId);
        std::vector<EmotePtr> optimistic;
        if (!badgeId.isEmpty())
        {
            for (const auto &opt : std::as_const(this->cyexDeckBadges_))
            {
                if (opt.id == badgeId)
                {
                    if (auto emote =
                            CyexDeckBadges::makeBadgeFromGraphQL(opt.rawBadge))
                    {
                        optimistic.push_back(std::move(emote));
                    }
                    break;
                }
            }
        }
        if (this->cyexDeckPlus_.value(QStringLiteral("active")).toBool() &&
            this->cyexDeckPlus_.value(QStringLiteral("shown")).toBool())
        {
            if (auto plusEmote = CyexDeckBadges::makePlusBadgeFromGraphQL(
                    this->cyexDeckPlus_.value(QStringLiteral("live")).toArray()))
            {
                optimistic.push_back(std::move(plusEmote));
            }
        }
        provider->setUserBadges(userId, std::move(optimistic));
    }

    this->cyexDeckSelected_ = badgeId;
    this->actionInFlight_ = true;
    this->setStatus(QStringLiteral("Updating cyex deck badge..."));
    this->rebuildContent();
    this->updatePreview();

    const QPointer<TwitchBadgePickerDialog> self = this;
    const auto mutation = QStringLiteral(
        "mutation PickDeckBadge($twitchId: String!, $badge: String) {"
        "  pickDeckBadge(twitchId: $twitchId, badge: $badge) {"
        "    available twitchId picked shown"
        "    badges {"
        "      id title number animated"
        "      images { size url }"
        "      animatedImages { size url }"
        "    }"
        "    plus { active shown live { size url } }"
        "  }"
        "}");
    const QJsonObject vars{
        {QStringLiteral("twitchId"), userId},
        {QStringLiteral("badge"),
         badgeId.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(badgeId)},
    };

    this->cyexRequest(
        mutation, vars,
        [self, userId, badgeId, title](const QJsonObject &data) {
            if (!self)
            {
                return;
            }
            self->applyCyexDeckData(
                data.value(QStringLiteral("pickDeckBadge")).toObject(), userId);
            self->actionInFlight_ = false;
            self->setStatus({});
            if (self->channel_ != nullptr)
            {
                self->channel_->addSystemMessage(
                    badgeId.isEmpty()
                        ? QStringLiteral("cyex deck badge hidden.")
                        : QStringLiteral("cyex deck badge set to: %1")
                              .arg(title));
            }
            self->rebuildContent();
            self->updatePreview();
        },
        [self, userId, prev, prevBadges](const QString &error) {
            if (!self)
            {
                return;
            }
            self->actionInFlight_ = false;
            self->cyexDeckSelected_ = prev;
            if (auto *provider = getApp()->getCyexDeckBadges())
            {
                provider->setUserBadges(userId, prevBadges);
            }
            self->setStatus(
                QStringLiteral("Could not change cyex deck badge: %1")
                    .arg(error),
                true);
            self->rebuildContent();
            self->updatePreview();
        });
}

void TwitchBadgePickerDialog::turtegRequest(
    const QString &path, const std::optional<QJsonObject> &putBody,
    const std::function<void(const QJsonObject &data)> &onData,
    const std::function<void(const QString &error)> &onError)
{
    const QPointer<TwitchBadgePickerDialog> self = this;
    auto req = NetworkRequest(QUrl(QString::fromLatin1(TURTEG_API_BASE) + path),
                              putBody ? NetworkRequestType::Put
                                      : NetworkRequestType::Get)
                   .header("Accept", "application/json")
                   .header("Authorization",
                           "Bearer " + this->turtegToken_.toUtf8())
                   .timeout(15000);
    if (putBody)
    {
        req = std::move(req).json(*putBody);
    }

    std::move(req)
        .onSuccess([self, onData, onError](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            const auto obj = result.parseJson();
            const auto err =
                obj.value(QStringLiteral("error")).toString().trimmed();
            if (!err.isEmpty())
            {
                onError(err);
                return;
            }
            onData(obj);
        })
        .onError([self, onError](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            if (result.status() == 401 || result.status() == 403)
            {
                onError(QStringLiteral(
                    "Your TurtegBot login expired. Connect it again."));
                return;
            }
            const auto err = result.parseJson()
                                 .value(QStringLiteral("error"))
                                 .toString()
                                 .trimmed();
            onError(err.isEmpty() ? result.formatError() : err);
        })
        .execute();
}

void TwitchBadgePickerDialog::connectTurtegBot()
{
    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (!account || account->isAnon())
    {
        this->setStatus(
            QStringLiteral("Log in with Twitch to connect TurtegBot."), true);
        this->rebuildContent();
        return;
    }

    const QPointer<TwitchBadgePickerDialog> self = this;
    const auto pasted = this->askForToken(
        QStringLiteral("TurtegBot"),
        QStringLiteral("copy(localStorage.getItem('turteg-token'))"),
        QString::fromLatin1(TURTEG_SITE_URL), {},
        QStringLiteral("TurtegBot token"));
    if (!self || !pasted)
    {
        return;
    }

    auto value = pasted->trimmed();
    if (value.startsWith(QStringLiteral("Bearer "), Qt::CaseInsensitive))
    {
        value = value.mid(7).trimmed();
    }
    if (value.isEmpty())
    {
        this->setStatus(QStringLiteral("Paste a valid TurtegBot token."), true);
        this->rebuildContent();
        return;
    }

    this->turtegToken_ = value;
    this->turtegTokenRead_ = true;
    this->turtegUserId_.clear();
    this->turtegLoaded_ = false;
    Credentials::instance().set(QString::fromLatin1(TURTEG_CREDENTIAL_PROVIDER),
                                account->getUserId(), value);
    this->setStatus({});
    this->loadTurtegBot(true);
}

void TwitchBadgePickerDialog::disconnectTurtegBot()
{
    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (account && !account->isAnon())
    {
        Credentials::instance().erase(
            QString::fromLatin1(TURTEG_CREDENTIAL_PROVIDER),
            account->getUserId());
    }
    this->turtegToken_.clear();
    this->turtegUserId_.clear();
    this->turtegLoaded_ = false;
    this->turtegBadges_.clear();
    this->turtegSelected_.clear();
    this->setStatus({});
    this->rebuildContent();
}

void TwitchBadgePickerDialog::loadTurtegBot(bool force)
{
    if (this->turtegLoading_ || (this->turtegLoaded_ && !force))
    {
        return;
    }

    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (!account || account->isAnon())
    {
        this->setStatus(
            QStringLiteral("Log in with Twitch to connect TurtegBot."), true);
        this->rebuildContent();
        return;
    }

    if (!this->turtegTokenRead_)
    {
        this->turtegLoading_ = true;
        this->setStatus(QStringLiteral("Loading TurtegBot..."));
        this->rebuildContent();
        const QPointer<TwitchBadgePickerDialog> self = this;
        Credentials::instance().get(
            QString::fromLatin1(TURTEG_CREDENTIAL_PROVIDER),
            account->getUserId(), this, [self](const QString &token) {
                if (!self)
                {
                    return;
                }
                self->turtegTokenRead_ = true;
                self->turtegToken_ = token;
                self->turtegLoading_ = false;
                self->setStatus({});
                self->loadTurtegBot(true);
            });
        return;
    }

    if (this->turtegToken_.isEmpty())
    {
        this->rebuildContent();
        return;
    }

    this->turtegLoading_ = true;
    this->setStatus(QStringLiteral("Loading TurtegBot badges..."));
    this->rebuildContent();

    const QPointer<TwitchBadgePickerDialog> self = this;
    const auto fallbackTwitchId = account->getUserId();

    this->turtegRequest(
        QStringLiteral("/users/me"), std::nullopt,
        [self, fallbackTwitchId](const QJsonObject &me) {
            if (!self)
            {
                return;
            }
            const auto idVal = me.value(QStringLiteral("id"));
            const auto turtegId = idVal.isString()
                                      ? idVal.toString().trimmed()
                                      : QString::number(idVal.toInteger());
            const auto twitchIdVal = me.value(QStringLiteral("twitchId"));
            auto twitchId = twitchIdVal.isString()
                                ? twitchIdVal.toString().trimmed()
                                : QString{};
            if (twitchId.isEmpty())
            {
                twitchId = fallbackTwitchId;
            }
            if (turtegId.isEmpty() || turtegId == QStringLiteral("0"))
            {
                self->turtegLoading_ = false;
                self->turtegLoaded_ = false;
                self->setStatus(
                    QStringLiteral("Could not determine TurtegBot user ID."),
                    true);
                self->rebuildContent();
                return;
            }
            self->turtegUserId_ = turtegId;

            self->turtegRequest(
                QStringLiteral("/entitlements/%1/badges").arg(turtegId),
                std::nullopt,
                [self, twitchId](const QJsonObject &res) {
                    if (!self)
                    {
                        return;
                    }
                    self->turtegBadges_.clear();
                    self->turtegSelected_.clear();
                    for (const auto &val :
                         res.value(QStringLiteral("badges")).toArray())
                    {
                        if (!val.isObject())
                        {
                            continue;
                        }
                        const auto obj = val.toObject();
                        const auto id =
                            obj.value(QStringLiteral("id")).toString().trimmed();
                        if (id.isEmpty())
                        {
                            continue;
                        }
                        const auto urls =
                            obj.value(QStringLiteral("urls")).toObject();
                        const auto fallbackImg =
                            obj.value(QStringLiteral("image")).toString().trimmed();
                        auto img1 =
                            urls.value(QStringLiteral("1")).toString().trimmed();
                        if (img1.isEmpty())
                        {
                            img1 = fallbackImg;
                        }
                        if (img1.isEmpty())
                        {
                            continue;
                        }
                        const auto img2 =
                            urls.value(QStringLiteral("2")).toString().trimmed();
                        auto img4 =
                            urls.value(QStringLiteral("4")).toString().trimmed();
                        if (img4.isEmpty())
                        {
                            img4 = urls.value(QStringLiteral("3"))
                                       .toString()
                                       .trimmed();
                        }
                        auto title = obj.value(QStringLiteral("title"))
                                         .toString()
                                         .trimmed();
                        title.replace(QStringLiteral("TurtegBot"), QString{},
                                      Qt::CaseInsensitive);
                        title = title.trimmed();
                        if (title.isEmpty())
                        {
                            title = id;
                        }

                        for (const auto &uVal :
                             obj.value(QStringLiteral("users")).toArray())
                        {
                            if (uVal.toString().trimmed() == twitchId)
                            {
                                self->turtegSelected_ = id;
                                break;
                            }
                        }

                        self->turtegBadges_.push_back({
                            .id = id,
                            .badge =
                                makeSimpleGqlBadge(id, title, img1, img2, img4),
                            .rawBadge = obj,
                        });
                    }

                    self->turtegLoading_ = false;
                    self->turtegLoaded_ = true;
                    self->setStatus({});
                    self->rebuildContent();
                },
                [self](const QString &error) {
                    if (!self)
                    {
                        return;
                    }
                    self->turtegLoading_ = false;
                    self->turtegLoaded_ = false;
                    self->setStatus(
                        QStringLiteral("Could not load TurtegBot badges: %1")
                            .arg(error),
                        true);
                    self->rebuildContent();
                });
        },
        [self](const QString &error) {
            if (!self)
            {
                return;
            }
            self->turtegLoading_ = false;
            self->turtegLoaded_ = false;
            self->setStatus(error, true);
            self->rebuildContent();
        });
}

void TwitchBadgePickerDialog::rebuildTurtegBot()
{
    const bool connected = !this->turtegToken_.isEmpty();

    auto *headerRow = new QWidget(this->contentWidget_);
    auto *header = new QHBoxLayout(headerRow);
    header->setContentsMargins(0, 0, 0, 0);
    auto *texts = new QVBoxLayout();
    texts->setSpacing(0);
    auto *title = new QLabel(QStringLiteral("TurtegBot badges"),
                             this->contentWidget_);
    title->setObjectName("TwitchBadgePickerSectionLabel");
    texts->addWidget(title);
    auto *hint = new QLabel(
        connected ? QStringLiteral("Click a badge to wear it in chat.")
                  : QStringLiteral("Connect TurtegBot to choose your badge."),
        this->contentWidget_);
    hint->setWordWrap(true);
    texts->addWidget(hint);
    header->addLayout(texts, 1);

    auto *connectButton =
        new QPushButton(connected ? "Disconnect" : "Connect", headerRow);
    connectButton->setCursor(Qt::PointingHandCursor);
    connectButton->setEnabled(!this->turtegLoading_ && !this->actionInFlight_);
    QObject::connect(connectButton, &QPushButton::clicked, this,
                     [this, connected] {
                         QTimer::singleShot(0, this, [this, connected] {
                             if (connected)
                             {
                                 this->disconnectTurtegBot();
                             }
                             else
                             {
                                 this->connectTurtegBot();
                             }
                         });
                     });
    header->addWidget(connectButton, 0, Qt::AlignTop);
    this->contentLayout_->addWidget(headerRow);

    if (!connected || this->turtegLoading_ || !this->turtegLoaded_)
    {
        return;
    }

    if (this->turtegBadges_.isEmpty())
    {
        this->contentLayout_->addWidget(makeEmptyListLabel(
            QStringLiteral("You don't have any TurtegBot badges yet."),
            this->contentWidget_));
        return;
    }

    const auto needle = this->searchQuery_.trimmed();
    const int gridColumns = this->badgeGridColumns();
    auto *gridWidget = new QWidget(this->contentWidget_);
    auto *grid = new QGridLayout(gridWidget);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(BADGE_GRID_SPACING);

    int row = 0;
    int col = 0;
    const auto next = [&] {
        if (++col >= gridColumns)
        {
            col = 0;
            ++row;
        }
    };

    if (needle.isEmpty())
    {
        auto *noBadgeTile = new NoBadgeTileButton(gridWidget);
        noBadgeTile->setToolTip(QStringLiteral("No TurtegBot badge"));
        noBadgeTile->setEnabled(!this->actionInFlight_);
        noBadgeTile->setSelected(this->turtegSelected_.isEmpty());
        QObject::connect(noBadgeTile, &QPushButton::clicked, this, [this] {
            this->selectTurtegBot({}, QStringLiteral("none"), {});
        });
        grid->addWidget(noBadgeTile, row, col);
        next();
    }

    int shown = 0;
    for (const auto &opt : std::as_const(this->turtegBadges_))
    {
        if (!badgeMatchesSearch(opt.badge, needle))
        {
            continue;
        }
        auto *tile = new BadgeTileButton(opt.badge, gridWidget);
        tile->setSelected(this->turtegSelected_ == opt.id);
        tile->setEnabled(!this->actionInFlight_);
        QObject::connect(tile, &QPushButton::clicked, this, [this, opt] {
            this->selectTurtegBot(opt.id, opt.badge.title, opt.rawBadge);
        });
        grid->addWidget(tile, row, col);
        ++shown;
        next();
    }

    if (shown == 0 && !needle.isEmpty())
    {
        gridWidget->deleteLater();
        this->contentLayout_->addWidget(makeEmptyListLabel(
            QStringLiteral("No matching badges."), this->contentWidget_));
        return;
    }

    this->contentLayout_->addWidget(gridWidget);
}

void TwitchBadgePickerDialog::selectTurtegBot(const QString &badgeId,
                                              const QString &title,
                                              const QJsonObject &rawBadge)
{
    if (this->actionInFlight_ || this->turtegUserId_.isEmpty())
    {
        return;
    }
    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (!account || account->isAnon())
    {
        return;
    }

    const auto userId = account->getUserId();
    const auto prev = this->turtegSelected_;
    this->turtegSelected_ = badgeId;
    this->actionInFlight_ = true;
    this->setStatus(QStringLiteral("Updating TurtegBot badge..."));
    this->rebuildContent();

    const QPointer<TwitchBadgePickerDialog> self = this;
    const QJsonObject body{
        {QStringLiteral("badgeId"),
         badgeId.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(badgeId)},
    };

    this->turtegRequest(
        QStringLiteral("/entitlements/%1/badges").arg(this->turtegUserId_),
        body,
        [self, userId, badgeId, title, rawBadge](const QJsonObject &) {
            if (!self)
            {
                return;
            }
            self->turtegSelected_ = badgeId;
            if (auto *provider = getApp()->getTurtegBotBadges())
            {
                provider->setUserBadge(
                    userId, rawBadge.isEmpty()
                                ? nullptr
                                : TurtegBotBadges::makeBadgeFromJson(rawBadge));
                provider->reload();
            }
            self->actionInFlight_ = false;
            self->setStatus({});
            if (self->channel_ != nullptr)
            {
                self->channel_->addSystemMessage(
                    badgeId.isEmpty()
                        ? QStringLiteral("TurtegBot badge hidden.")
                        : QStringLiteral("TurtegBot badge set to: %1")
                              .arg(title));
            }
            self->rebuildContent();
            self->updatePreview();
        },
        [self, prev](const QString &error) {
            if (!self)
            {
                return;
            }
            self->actionInFlight_ = false;
            self->turtegSelected_ = prev;
            self->setStatus(
                QStringLiteral("Could not change TurtegBot badge: %1")
                    .arg(error),
                true);
            self->rebuildContent();
        });
}

namespace {

QString formatThisgeBadgeId(const QString &id)
{
    if (id.startsWith(QStringLiteral("bg_")))
    {
        const auto parts = id.mid(3).split(u'_', Qt::SkipEmptyParts);
        if (parts.size() >= 2)
        {
            auto rarity = parts[0];
            rarity[0] = rarity[0].toUpper();
            return QStringLiteral("%1 #%2").arg(rarity, parts[1]);
        }
    }
    return id;
}

QString parseThisgeCookie(const QString &raw)
{
    auto value = raw.trimmed();
    if (value.isEmpty() || value.contains(u'\n') || value.contains(u'\r'))
    {
        return {};
    }

    auto stripMatchingQuotes = [](QString &s) {
        while (s.size() >= 2 &&
               ((s.front() == u'"' && s.back() == u'"') ||
                (s.front() == u'\'' && s.back() == u'\'')))
        {
            s = s.mid(1, s.size() - 2).trimmed();
        }
    };

    stripMatchingQuotes(value);

    if (value.startsWith(QStringLiteral("Cookie:"), Qt::CaseInsensitive))
    {
        value = value.mid(7).trimmed();
    }

    const auto sessionIdx =
        value.indexOf(QStringLiteral("thisge:session="), 0,
                      Qt::CaseInsensitive);
    if (sessionIdx >= 0)
    {
        return sanitizeCookieValue(value.mid(sessionIdx),
                                   QStringLiteral("thisge:session"));
    }

    stripMatchingQuotes(value);
    return value;
}

}  // namespace

void TwitchBadgePickerDialog::thisgeRequestWithCookie(
    const QString &cookie, const QString &path,
    const std::optional<QJsonObject> &postBody,
    const std::function<void(const QJsonObject &data)> &onData,
    const std::function<void(const QString &error)> &onError)
{
    const QPointer<TwitchBadgePickerDialog> self = this;
    auto req =
        NetworkRequest(QUrl(QString::fromLatin1(THISGE_API_BASE) + path),
                       postBody ? NetworkRequestType::Post
                                : NetworkRequestType::Get)
            .header("Cookie", "thisge:session=" + cookie.toUtf8())
            .header("Origin", THISGE_ORIGIN)
            .header("Accept", "application/json")
            .attribute(QNetworkRequest::CookieLoadControlAttribute,
                       QNetworkRequest::Manual)
            .attribute(QNetworkRequest::CookieSaveControlAttribute,
                       QNetworkRequest::Manual)
            .timeout(15000);
    if (postBody)
    {
        req = std::move(req).json(*postBody);
    }

    std::move(req)
        .onSuccess([self, onData, onError](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            const auto obj = result.parseJson();
            const auto err =
                obj.value(QStringLiteral("error")).toString().trimmed();
            if (!err.isEmpty())
            {
                onError(err);
                return;
            }
            onData(obj);
        })
        .onError([self, onError](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            if (result.status() == 401 || result.status() == 403)
            {
                onError(QStringLiteral(
                    "Your Thisge login expired. Connect it again."));
                return;
            }
            const auto err = result.parseJson()
                                 .value(QStringLiteral("error"))
                                 .toString()
                                 .trimmed();
            onError(err.isEmpty() ? result.formatError() : err);
        })
        .execute();
}

void TwitchBadgePickerDialog::thisgeRequest(
    const QString &path, const std::optional<QJsonObject> &postBody,
    const std::function<void(const QJsonObject &data)> &onData,
    const std::function<void(const QString &error)> &onError)
{
    this->thisgeRequestWithCookie(this->thisgeCookie_, path, postBody, onData,
                                  onError);
}

void TwitchBadgePickerDialog::connectThisge()
{
    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (!account || account->isAnon())
    {
        this->setStatus(QStringLiteral("Log in with Twitch to connect Thisge."),
                        true);
        this->rebuildContent();
        return;
    }

    const auto deactivateAction = this->windowDeactivateAction;
    this->windowDeactivateAction = WindowDeactivateAction::Nothing;
    const QPointer<TwitchBadgePickerDialog> self = this;

    QDialog dialog;
    dialog.setWindowTitle(QStringLiteral("Connect Thisge"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *intro = new QLabel(
        QStringLiteral(
            "Thisge stores its session cookie on https://api.thisge.app "
            "(not on https://thisge.app).\n\n"
            "1. Click \"1. Open thisge.app (sign in)\" and sign in with Twitch "
            "(if not already signed in).\n"
            "2. Click \"2. Open api.thisge.app (get cookie)\" — if signed in, "
            "the page shows {\"user\":{...}}.\n"
            "3. On that api.thisge.app tab, press F12 -> Storage / Application "
            "-> Cookies -> https://api.thisge.app.\n"
            "4. Copy the value of \"thisge:session\" (or the Cookie: header "
            "from the Network tab) and paste it below.\n\n"
            "It stays on this device."),
        &dialog);
    intro->setWordWrap(true);
    layout->addWidget(intro);

    auto *openSiteButton =
        new QPushButton(QStringLiteral("1. Open thisge.app (sign in)"), &dialog);
    QObject::connect(openSiteButton, &QPushButton::clicked, &dialog, [] {
        QDesktopServices::openUrl(QUrl(QString::fromLatin1(THISGE_SITE_URL)));
    });
    layout->addWidget(openSiteButton);

    auto *openApiButton = new QPushButton(
        QStringLiteral("2. Open api.thisge.app (get cookie)"), &dialog);
    QObject::connect(openApiButton, &QPushButton::clicked, &dialog, [] {
        QDesktopServices::openUrl(
            QUrl(QString::fromLatin1(THISGE_AUTH_ME_URL)));
    });
    layout->addWidget(openApiButton);

    auto *tokenInput = new QLineEdit(&dialog);
    tokenInput->setPlaceholderText(QStringLiteral("Value of thisge:session"));
    tokenInput->setEchoMode(QLineEdit::Password);
    layout->addWidget(tokenInput);

    auto *buttons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog,
                     &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog,
                     &QDialog::reject);
    layout->addWidget(buttons);

    const auto accepted = dialog.exec() == QDialog::Accepted;
    if (!self)
    {
        return;
    }
    this->windowDeactivateAction = deactivateAction;
    this->activateWindow();
    if (!accepted)
    {
        return;
    }

    const auto sid = parseThisgeCookie(tokenInput->text());
    if (sid.isEmpty())
    {
        this->setStatus(
            QStringLiteral("Paste a valid Thisge thisge:session cookie."), true);
        this->rebuildContent();
        return;
    }

    const auto userId = account->getUserId();
    this->thisgeLoading_ = true;
    this->setStatus(QStringLiteral("Verifying Thisge login..."));
    this->rebuildContent();

    this->thisgeRequestWithCookie(
        sid, QStringLiteral("/auth/me"), std::nullopt,
        [self, userId, sid](const QJsonObject &data) {
            if (!self)
            {
                return;
            }
            if (!data.value(QStringLiteral("user")).isObject())
            {
                self->thisgeLoading_ = false;
                if (self->view_ == View::Thisge)
                {
                    self->setStatus(
                        QStringLiteral(
                            "Could not connect Thisge: Invalid or expired "
                            "thisge:session cookie. Make sure "
                            "api.thisge.app/auth/me shows {\"user\":{...}}."),
                        true);
                    self->rebuildContent();
                }
                return;
            }
            self->thisgeLoading_ = false;
            self->thisgeCookie_ = sid;
            self->thisgeCookieRead_ = true;
            self->thisgeLoaded_ = false;
            Credentials::instance().set(
                QString::fromLatin1(THISGE_CREDENTIAL_PROVIDER), userId, sid);
            if (self->view_ == View::Thisge)
            {
                self->setStatus({});
            }
            self->loadThisge(true);
        },
        [self](const QString &error) {
            if (!self)
            {
                return;
            }
            self->thisgeLoading_ = false;
            if (self->view_ == View::Thisge)
            {
                self->setStatus(
                    QStringLiteral("Could not connect Thisge: %1").arg(error),
                    true);
                self->rebuildContent();
            }
        });
}

void TwitchBadgePickerDialog::disconnectThisge()
{
    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (account && !account->isAnon())
    {
        Credentials::instance().erase(
            QString::fromLatin1(THISGE_CREDENTIAL_PROVIDER),
            account->getUserId());
    }
    this->thisgeCookie_.clear();
    this->thisgeLoaded_ = false;
    this->thisgeBadges_.clear();
    this->thisgeSelected_.clear();
    this->setStatus({});
    this->rebuildContent();
}

void TwitchBadgePickerDialog::loadThisge(bool force)
{
    if (this->thisgeLoading_ || (this->thisgeLoaded_ && !force))
    {
        return;
    }

    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (!account || account->isAnon())
    {
        this->setStatus(QStringLiteral("Log in with Twitch to connect Thisge."),
                        true);
        this->rebuildContent();
        return;
    }

    if (!this->thisgeCookieRead_)
    {
        this->thisgeLoading_ = true;
        this->setStatus(QStringLiteral("Loading Thisge..."));
        this->rebuildContent();
        const QPointer<TwitchBadgePickerDialog> self = this;
        Credentials::instance().get(
            QString::fromLatin1(THISGE_CREDENTIAL_PROVIDER),
            account->getUserId(), this, [self](const QString &cookie) {
                if (!self)
                {
                    return;
                }
                self->thisgeCookieRead_ = true;
                self->thisgeCookie_ = cookie;
                self->thisgeLoading_ = false;
                self->setStatus({});
                self->loadThisge(true);
            });
        return;
    }

    if (this->thisgeCookie_.isEmpty())
    {
        this->rebuildContent();
        return;
    }

    this->thisgeLoading_ = true;
    this->setStatus(QStringLiteral("Loading Thisge badges..."));
    this->rebuildContent();

    const QPointer<TwitchBadgePickerDialog> self = this;
    this->thisgeRequest(
        QStringLiteral("/badges/mine"), std::nullopt,
        [self](const QJsonObject &mine) {
            if (!self)
            {
                return;
            }
            const auto activeBadgeId =
                mine.value(QStringLiteral("activeBadgeId")).toString().trimmed();
            QStringList ownedIds;
            for (const auto &v :
                 mine.value(QStringLiteral("badgeIds")).toArray())
            {
                const auto id = v.toString().trimmed();
                if (!id.isEmpty())
                {
                    ownedIds.append(id);
                }
            }

            auto finishMerge = [self, activeBadgeId,
                                ownedIds](const QJsonArray &specialBadges) {
                if (!self)
                {
                    return;
                }
                self->thisgeBadges_.clear();
                self->thisgeSelected_ = activeBadgeId;
                QSet<QString> seen;

                for (const auto &val : specialBadges)
                {
                    if (!val.isObject())
                    {
                        continue;
                    }
                    const auto obj = val.toObject();
                    const auto id =
                        obj.value(QStringLiteral("id")).toString().trimmed();
                    if (id.isEmpty() || seen.contains(id))
                    {
                        continue;
                    }
                    auto imageUrl = obj.value(QStringLiteral("imageUrl"))
                                        .toString()
                                        .trimmed();
                    if (imageUrl.startsWith(u'/'))
                    {
                        imageUrl = QString::fromLatin1(THISGE_ORIGIN) + imageUrl;
                    }
                    if (imageUrl.isEmpty())
                    {
                        continue;
                    }
                    auto name =
                        obj.value(QStringLiteral("name")).toString().trimmed();
                    if (name.isEmpty())
                    {
                        name = id;
                    }
                    seen.insert(id);
                    self->thisgeBadges_.push_back({
                        .id = id,
                        .name = name,
                        .imageUrl = imageUrl,
                        .badge = makeSimpleGqlBadge(id, name, imageUrl),
                    });
                }

                auto *provider = getApp()->getThisgeBadges();
                for (const auto &id : ownedIds)
                {
                    if (seen.contains(id))
                    {
                        continue;
                    }
                    const auto imageUrl =
                        QStringLiteral("https://thisge.app/tgchests/badges/%1.webp")
                            .arg(id);
                    QString name =
                        provider != nullptr ? provider->knownBadgeName(id)
                                            : QString{};
                    if (name.isEmpty())
                    {
                        name = formatThisgeBadgeId(id);
                    }
                    seen.insert(id);
                    self->thisgeBadges_.push_back({
                        .id = id,
                        .name = name,
                        .imageUrl = imageUrl,
                        .badge = makeSimpleGqlBadge(id, name, imageUrl),
                    });
                }

                self->thisgeLoading_ = false;
                self->thisgeLoaded_ = true;
                if (self->view_ == View::Thisge)
                {
                    self->setStatus({});
                    self->rebuildContent();
                }
            };

            self->thisgeRequest(
                QStringLiteral("/cosmetics/special"), std::nullopt,
                [finishMerge](const QJsonObject &special) {
                    finishMerge(
                        special.value(QStringLiteral("badges")).toArray());
                },
                [finishMerge](const QString &) {
                    finishMerge({});
                });
        },
        [self](const QString &error) {
            if (!self)
            {
                return;
            }
            self->thisgeLoading_ = false;
            self->thisgeLoaded_ = false;
            if (self->view_ == View::Thisge)
            {
                self->setStatus(
                    QStringLiteral("Could not load Thisge badges: %1")
                        .arg(error),
                    true);
                self->rebuildContent();
            }
        });
}

void TwitchBadgePickerDialog::rebuildThisge()
{
    const bool connected = !this->thisgeCookie_.isEmpty();

    auto *headerRow = new QWidget(this->contentWidget_);
    auto *header = new QHBoxLayout(headerRow);
    header->setContentsMargins(0, 0, 0, 0);
    auto *texts = new QVBoxLayout();
    texts->setSpacing(0);
    auto *title = new QLabel(QStringLiteral("Thisge badges"),
                             this->contentWidget_);
    title->setObjectName("TwitchBadgePickerSectionLabel");
    texts->addWidget(title);
    auto *hint = new QLabel(
        connected ? QStringLiteral("Click a badge to wear it in chat.")
                  : QStringLiteral("Connect Thisge to choose your badge."),
        this->contentWidget_);
    hint->setWordWrap(true);
    texts->addWidget(hint);
    header->addLayout(texts, 1);

    auto *connectButton =
        new QPushButton(connected ? "Disconnect" : "Connect", headerRow);
    connectButton->setCursor(Qt::PointingHandCursor);
    connectButton->setEnabled(!this->thisgeLoading_ && !this->actionInFlight_);
    QObject::connect(connectButton, &QPushButton::clicked, this,
                     [this, connected] {
                         QTimer::singleShot(0, this, [this, connected] {
                             if (connected)
                             {
                                 this->disconnectThisge();
                             }
                             else
                             {
                                 this->connectThisge();
                             }
                         });
                     });
    header->addWidget(connectButton, 0, Qt::AlignTop);
    this->contentLayout_->addWidget(headerRow);

    if (!connected || this->thisgeLoading_ || !this->thisgeLoaded_)
    {
        return;
    }

    if (this->thisgeBadges_.isEmpty())
    {
        this->contentLayout_->addWidget(makeEmptyListLabel(
            QStringLiteral("You don't have any Thisge badges yet."),
            this->contentWidget_));
        return;
    }

    const auto needle = this->searchQuery_.trimmed();
    const int gridColumns = this->badgeGridColumns();
    auto *gridWidget = new QWidget(this->contentWidget_);
    auto *grid = new QGridLayout(gridWidget);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(BADGE_GRID_SPACING);

    int row = 0;
    int col = 0;
    const auto next = [&] {
        if (++col >= gridColumns)
        {
            col = 0;
            ++row;
        }
    };

    if (needle.isEmpty())
    {
        auto *noBadgeTile = new NoBadgeTileButton(gridWidget);
        noBadgeTile->setToolTip(QStringLiteral("No Thisge badge"));
        noBadgeTile->setEnabled(!this->actionInFlight_);
        noBadgeTile->setSelected(this->thisgeSelected_.isEmpty());
        QObject::connect(noBadgeTile, &QPushButton::clicked, this, [this] {
            this->selectThisge({}, QStringLiteral("none"), {});
        });
        grid->addWidget(noBadgeTile, row, col);
        next();
    }

    int shown = 0;
    for (const auto &opt : std::as_const(this->thisgeBadges_))
    {
        if (!badgeMatchesSearch(opt.badge, needle))
        {
            continue;
        }
        auto *tile = new BadgeTileButton(opt.badge, gridWidget);
        tile->setSelected(this->thisgeSelected_ == opt.id);
        tile->setEnabled(!this->actionInFlight_);
        QObject::connect(tile, &QPushButton::clicked, this, [this, opt] {
            this->selectThisge(opt.id, opt.name, opt.imageUrl);
        });
        grid->addWidget(tile, row, col);
        ++shown;
        next();
    }

    if (shown == 0 && !needle.isEmpty())
    {
        gridWidget->deleteLater();
        this->contentLayout_->addWidget(makeEmptyListLabel(
            QStringLiteral("No matching badges."), this->contentWidget_));
        return;
    }

    this->contentLayout_->addWidget(gridWidget);
}

void TwitchBadgePickerDialog::selectThisge(const QString &badgeId,
                                           const QString &name,
                                           const QString &imageUrl)
{
    if (this->actionInFlight_)
    {
        return;
    }
    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (!account || account->isAnon())
    {
        return;
    }

    const auto loginName = account->getUserName();
    const auto prev = this->thisgeSelected_;
    this->thisgeSelected_ = badgeId;
    this->actionInFlight_ = true;
    this->setStatus(QStringLiteral("Updating Thisge badge..."));
    this->rebuildContent();

    const QPointer<TwitchBadgePickerDialog> self = this;
    const QJsonObject body{
        {QStringLiteral("badgeId"),
         badgeId.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(badgeId)},
    };

    this->thisgeRequest(
        QStringLiteral("/badges/active"), body,
        [self, loginName, badgeId, name, imageUrl](const QJsonObject &) {
            if (!self)
            {
                return;
            }
            self->thisgeSelected_ = badgeId;
            if (auto *provider = getApp()->getThisgeBadges())
            {
                provider->setUserBadge(
                    loginName,
                    badgeId.isEmpty()
                        ? nullptr
                        : ThisgeBadges::makeBadge(badgeId, name, imageUrl));
                provider->reload();
            }
            self->actionInFlight_ = false;
            self->setStatus({});
            if (self->channel_ != nullptr)
            {
                self->channel_->addSystemMessage(
                    badgeId.isEmpty()
                        ? QStringLiteral("Thisge badge hidden.")
                        : QStringLiteral("Thisge badge set to: %1").arg(name));
            }
            self->rebuildContent();
            self->updatePreview();
        },
        [self, prev](const QString &error) {
            if (!self)
            {
                return;
            }
            self->actionInFlight_ = false;
            self->thisgeSelected_ = prev;
            self->setStatus(
                QStringLiteral("Could not change Thisge badge: %1").arg(error),
                true);
            self->rebuildContent();
        });
}

namespace {

struct ParsedWydiosCredential {
    QString token;
    bool preferCookie = false;
};

ParsedWydiosCredential parseWydiosCredential(const QString &raw)
{
    ParsedWydiosCredential out;
    auto value = raw.trimmed();
    if (value.isEmpty() || value.contains(u'\n') || value.contains(u'\r'))
    {
        return out;
    }

    auto stripMatchingQuotes = [](QString &s) {
        while (s.size() >= 2 &&
               ((s.front() == u'"' && s.back() == u'"') ||
                (s.front() == u'\'' && s.back() == u'\'')))
        {
            s = s.mid(1, s.size() - 2).trimmed();
        }
    };

    stripMatchingQuotes(value);

    if (value.startsWith(WYDIOS_COOKIE_PREFIX))
    {
        out.preferCookie = true;
        value = value.mid(WYDIOS_COOKIE_PREFIX.size()).trimmed();
        stripMatchingQuotes(value);
    }

    if (value.startsWith(QStringLiteral("Cookie:"), Qt::CaseInsensitive))
    {
        out.preferCookie = true;
        value = value.mid(7).trimmed();
    }
    else if (value.startsWith(QStringLiteral("Authorization:"),
                              Qt::CaseInsensitive))
    {
        value = value.mid(14).trimmed();
    }

    if (value.startsWith(QStringLiteral("Bearer "), Qt::CaseInsensitive))
    {
        value = value.mid(7).trimmed();
    }

    const auto sessionIdx =
        value.indexOf(QStringLiteral("wydios_session="), 0,
                      Qt::CaseInsensitive);
    if (sessionIdx >= 0)
    {
        out.preferCookie = true;
        value = sanitizeCookieValue(value.mid(sessionIdx),
                                    QStringLiteral("wydios_session"));
    }
    else
    {
        stripMatchingQuotes(value);
    }

    if (value.isEmpty() ||
        value.compare(QStringLiteral("undefined"), Qt::CaseInsensitive) == 0 ||
        value.compare(QStringLiteral("null"), Qt::CaseInsensitive) == 0)
    {
        return {};
    }

    out.token = value;
    return out;
}

bool isWydiosAuthCode(const QString &code)
{
    return code == QStringLiteral("INVALID_TOKEN") ||
           code == QStringLiteral("INVALID_SESSION") ||
           code == QStringLiteral("NOT_AUTHENTICATED") ||
           code == QStringLiteral("UNAUTHORIZED");
}

}  // namespace

void TwitchBadgePickerDialog::wydiosRequestWithToken(
    const QString &token, bool useCookie, bool allowAuthFallback,
    const QString &path, const std::optional<QJsonObject> &patchBody,
    const std::function<void(const QJsonObject &data, bool usedCookie)> &onData,
    const std::function<void(const QString &error)> &onError)
{
    const QPointer<TwitchBadgePickerDialog> self = this;
    auto req =
        NetworkRequest(QUrl(QString::fromLatin1(WYDIOS_API_BASE) + path),
                       patchBody ? NetworkRequestType::Patch
                                 : NetworkRequestType::Get)
            .header("Accept", "application/json")
            .attribute(QNetworkRequest::CookieLoadControlAttribute,
                       QNetworkRequest::Manual)
            .attribute(QNetworkRequest::CookieSaveControlAttribute,
                       QNetworkRequest::Manual)
            .timeout(15000);
    if (useCookie)
    {
        req = std::move(req)
                  .header("Cookie", "wydios_session=" + token.toUtf8())
                  .header("Origin", WYDIOS_ORIGIN);
    }
    else
    {
        req = std::move(req).header("Authorization",
                                    "Bearer " + token.toUtf8());
    }
    if (patchBody)
    {
        req = std::move(req).json(*patchBody);
    }

    const auto expiredMsg = QStringLiteral(
        "Your Wydios API token or session cookie is invalid or expired. "
        "Connect it again.");

    std::move(req)
        .onSuccess([self, token, useCookie, allowAuthFallback, path, patchBody,
                    onData, onError, expiredMsg](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            const auto root = result.parseJson();
            if (root.value(QStringLiteral("error")).toBool())
            {
                const auto dataObj = root.value(QStringLiteral("data")).toObject();
                const auto code =
                    dataObj.value(QStringLiteral("code")).toString().trimmed();
                if (isWydiosAuthCode(code))
                {
                    if (allowAuthFallback)
                    {
                        self->wydiosRequestWithToken(token, !useCookie, false,
                                                     path, patchBody, onData,
                                                     onError);
                        return;
                    }
                    onError(expiredMsg);
                    return;
                }
                const auto reason = dataObj.value(QStringLiteral("reason"))
                                        .toString()
                                        .trimmed();
                onError(reason.isEmpty()
                            ? QStringLiteral("Wydios request failed.")
                            : reason);
                return;
            }
            onData(root.value(QStringLiteral("data")).toObject(), useCookie);
        })
        .onError([self, token, useCookie, allowAuthFallback, path, patchBody,
                  onData, onError, expiredMsg](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            const auto root = result.parseJson();
            const auto dataObj = root.value(QStringLiteral("data")).toObject();
            const auto code =
                dataObj.value(QStringLiteral("code")).toString().trimmed();
            if (result.status() == 401 || isWydiosAuthCode(code))
            {
                if (allowAuthFallback)
                {
                    self->wydiosRequestWithToken(token, !useCookie, false, path,
                                                 patchBody, onData, onError);
                    return;
                }
                onError(expiredMsg);
                return;
            }
            if (result.status() == 404 &&
                code == QStringLiteral("USER_NOT_FOUND"))
            {
                onError(QStringLiteral(
                    "No Wydios account linked to your Twitch account. Connect "
                    "Twitch on wydios.de/dashboard."));
                return;
            }
            const auto reason =
                dataObj.value(QStringLiteral("reason")).toString().trimmed();
            onError(reason.isEmpty() ? result.formatError() : reason);
        })
        .execute();
}

void TwitchBadgePickerDialog::wydiosRequest(
    const QString &path, const std::optional<QJsonObject> &patchBody,
    const std::function<void(const QJsonObject &data)> &onData,
    const std::function<void(const QString &error)> &onError)
{
    const auto parsed = parseWydiosCredential(this->wydiosToken_);
    if (parsed.token.isEmpty())
    {
        onError(QStringLiteral(
            "Your Wydios login is invalid. Disconnect and connect it again."));
        return;
    }

    const QPointer<TwitchBadgePickerDialog> self = this;
    this->wydiosRequestWithToken(
        parsed.token, parsed.preferCookie, true, path, patchBody,
        [self, token = parsed.token, onData](const QJsonObject &data,
                                             bool usedCookie) {
            if (!self)
            {
                return;
            }
            const auto canonical =
                usedCookie ? (WYDIOS_COOKIE_PREFIX.toString() + token) : token;
            if (self->wydiosToken_ != canonical)
            {
                self->wydiosToken_ = canonical;
                const auto account =
                    getApp()->getAccounts()->twitch.getCurrent();
                if (account && !account->isAnon())
                {
                    Credentials::instance().set(
                        QString::fromLatin1(WYDIOS_CREDENTIAL_PROVIDER),
                        account->getUserId(), canonical);
                }
            }
            onData(data);
        },
        onError);
}

void TwitchBadgePickerDialog::connectWydios()
{
    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (!account || account->isAnon())
    {
        this->setStatus(QStringLiteral("Log in with Twitch to connect Wydios."),
                        true);
        this->rebuildContent();
        return;
    }

    const QPointer<TwitchBadgePickerDialog> self = this;
    const auto pasted = this->askForToken(
        QStringLiteral("Wydios"), {}, QString::fromLatin1(WYDIOS_DASHBOARD_URL),
        QStringLiteral(
            "Option 1 (API Token):\n"
            "1. Click \"Open Wydios\" (opens wydios.de/dashboard) and sign in. "
            "Make sure Twitch is linked under Connected Accounts.\n"
            "2. Scroll to API ACCESS -> Create an API Token and click Create "
            "Token.\n"
            "3. Copy the token and paste it below.\n\n"
            "Option 2 (Session Cookie):\n"
            "Open DevTools (F12) -> Storage / Application -> Cookies -> "
            "https://api.wydios.de (or https://wydios.de), copy the value of "
            "\"wydios_session\" and paste it below (no prefix needed).\n\n"
            "It stays on this device."),
        QStringLiteral("Wydios API token or wydios_session cookie"));
    if (!self || !pasted)
    {
        return;
    }

    const auto parsed = parseWydiosCredential(*pasted);
    if (parsed.token.isEmpty())
    {
        this->setStatus(
            QStringLiteral(
                "Paste a valid Wydios API token or wydios_session cookie."),
            true);
        this->rebuildContent();
        return;
    }

    const auto userId = account->getUserId();
    this->wydiosLoading_ = true;
    this->setStatus(QStringLiteral("Verifying Wydios login..."));
    this->rebuildContent();

    this->wydiosRequestWithToken(
        parsed.token, parsed.preferCookie, true, QStringLiteral("/auth/session"),
        std::nullopt,
        [self, userId, token = parsed.token](const QJsonObject &data,
                                             bool usedCookie) {
            if (!self)
            {
                return;
            }
            if (!data.value(QStringLiteral("authenticated")).toBool() ||
                !data.value(QStringLiteral("user")).isObject())
            {
                self->wydiosLoading_ = false;
                if (self->view_ == View::Wydios)
                {
                    self->setStatus(
                        QStringLiteral("Could not connect Wydios: Invalid or "
                                       "expired API token or session cookie."),
                        true);
                    self->rebuildContent();
                }
                return;
            }
            const auto canonical =
                usedCookie ? (WYDIOS_COOKIE_PREFIX.toString() + token) : token;
            self->wydiosLoading_ = false;
            self->wydiosToken_ = canonical;
            self->wydiosTokenRead_ = true;
            self->wydiosLoaded_ = false;
            Credentials::instance().set(
                QString::fromLatin1(WYDIOS_CREDENTIAL_PROVIDER), userId,
                canonical);
            if (self->view_ == View::Wydios)
            {
                self->setStatus({});
            }
            self->loadWydios(true);
        },
        [self](const QString &error) {
            if (!self)
            {
                return;
            }
            self->wydiosLoading_ = false;
            if (self->view_ == View::Wydios)
            {
                self->setStatus(
                    QStringLiteral("Could not connect Wydios: %1").arg(error),
                    true);
                self->rebuildContent();
            }
        });
}

void TwitchBadgePickerDialog::disconnectWydios()
{
    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (account && !account->isAnon())
    {
        Credentials::instance().erase(
            QString::fromLatin1(WYDIOS_CREDENTIAL_PROVIDER),
            account->getUserId());
    }
    this->wydiosToken_.clear();
    this->wydiosLoaded_ = false;
    this->wydiosBadges_.clear();
    this->wydiosSelected_ = 0;
    this->setStatus({});
    this->rebuildContent();
}

void TwitchBadgePickerDialog::loadWydios(bool force)
{
    if (this->wydiosLoading_ || (this->wydiosLoaded_ && !force))
    {
        return;
    }

    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (!account || account->isAnon())
    {
        this->setStatus(QStringLiteral("Log in with Twitch to connect Wydios."),
                        true);
        this->rebuildContent();
        return;
    }

    if (!this->wydiosTokenRead_)
    {
        this->wydiosLoading_ = true;
        this->setStatus(QStringLiteral("Loading Wydios..."));
        this->rebuildContent();
        const QPointer<TwitchBadgePickerDialog> self = this;
        Credentials::instance().get(
            QString::fromLatin1(WYDIOS_CREDENTIAL_PROVIDER),
            account->getUserId(), this, [self](const QString &token) {
                if (!self)
                {
                    return;
                }
                self->wydiosTokenRead_ = true;
                self->wydiosToken_ = token;
                self->wydiosLoading_ = false;
                if (self->view_ == View::Wydios)
                {
                    self->setStatus({});
                }
                self->loadWydios(true);
            });
        return;
    }

    if (this->wydiosToken_.isEmpty())
    {
        this->rebuildContent();
        return;
    }

    const auto userId = account->getUserId();
    this->wydiosLoading_ = true;
    this->setStatus(QStringLiteral("Loading Wydios badges..."));
    this->rebuildContent();

    const QPointer<TwitchBadgePickerDialog> self = this;
    this->wydiosRequest(
        QStringLiteral("/user/cosmetics?platform=twitch&id=%1").arg(userId),
        std::nullopt,
        [self, userId](const QJsonObject &data) {
            if (!self)
            {
                return;
            }
            self->wydiosSelected_ =
                data.value(QStringLiteral("activeBadgeId")).toInt(0);
            self->wydiosBadges_.clear();

            QJsonObject selectedRaw;
            for (const auto &val :
                 data.value(QStringLiteral("badges")).toArray())
            {
                if (!val.isObject())
                {
                    continue;
                }
                const auto obj = val.toObject();
                const int id = obj.value(QStringLiteral("id")).toInt(0);
                if (id <= 0)
                {
                    continue;
                }
                const auto urls = obj.value(QStringLiteral("urls")).toObject();
                const auto img1 =
                    urls.value(QStringLiteral("18")).toString().trimmed();
                if (img1.isEmpty())
                {
                    continue;
                }
                const auto img2 =
                    urls.value(QStringLiteral("36")).toString().trimmed();
                const auto img4 =
                    urls.value(QStringLiteral("72")).toString().trimmed();
                auto name = obj.value(QStringLiteral("name")).toString().trimmed();
                if (name.isEmpty())
                {
                    name = obj.value(QStringLiteral("slug")).toString().trimmed();
                }
                if (name.isEmpty())
                {
                    name = QString::number(id);
                }
                if (id == self->wydiosSelected_)
                {
                    selectedRaw = obj;
                }
                self->wydiosBadges_.push_back({
                    .id = id,
                    .badge = makeSimpleGqlBadge(QString::number(id), name, img1,
                                                img2, img4),
                    .rawBadge = obj,
                });
            }

            if (auto *provider = getApp()->getWydiosBadges())
            {
                provider->setUserBadge(
                    userId, !selectedRaw.isEmpty()
                                ? WydiosBadges::makeBadgeFromJson(selectedRaw)
                                : nullptr);
            }

            self->wydiosLoading_ = false;
            self->wydiosLoaded_ = true;
            if (self->view_ == View::Wydios)
            {
                self->setStatus({});
                self->rebuildContent();
                self->updatePreview();
            }
        },
        [self](const QString &error) {
            if (!self)
            {
                return;
            }
            self->wydiosLoading_ = false;
            self->wydiosLoaded_ = false;
            if (self->view_ == View::Wydios)
            {
                self->setStatus(
                    QStringLiteral("Could not load Wydios badges: %1")
                        .arg(error),
                    true);
                self->rebuildContent();
            }
        });
}

void TwitchBadgePickerDialog::rebuildWydios()
{
    const bool connected = !this->wydiosToken_.isEmpty();

    auto *headerRow = new QWidget(this->contentWidget_);
    auto *header = new QHBoxLayout(headerRow);
    header->setContentsMargins(0, 0, 0, 0);
    auto *texts = new QVBoxLayout();
    texts->setSpacing(0);
    auto *title = new QLabel(QStringLiteral("Wydios badges"),
                             this->contentWidget_);
    title->setObjectName("TwitchBadgePickerSectionLabel");
    texts->addWidget(title);
    auto *hint = new QLabel(
        connected ? QStringLiteral("Click a badge to wear it in chat.")
                  : QStringLiteral("Connect Wydios to choose your badge."),
        this->contentWidget_);
    hint->setWordWrap(true);
    texts->addWidget(hint);
    header->addLayout(texts, 1);

    auto *connectButton =
        new QPushButton(connected ? "Disconnect" : "Connect", headerRow);
    connectButton->setCursor(Qt::PointingHandCursor);
    connectButton->setEnabled(!this->wydiosLoading_ && !this->actionInFlight_);
    QObject::connect(connectButton, &QPushButton::clicked, this,
                     [this, connected] {
                         QTimer::singleShot(0, this, [this, connected] {
                             if (connected)
                             {
                                 this->disconnectWydios();
                             }
                             else
                             {
                                 this->connectWydios();
                             }
                         });
                     });
    header->addWidget(connectButton, 0, Qt::AlignTop);
    this->contentLayout_->addWidget(headerRow);

    if (!connected || this->wydiosLoading_ || !this->wydiosLoaded_)
    {
        return;
    }

    if (this->wydiosBadges_.isEmpty())
    {
        this->contentLayout_->addWidget(makeEmptyListLabel(
            QStringLiteral("You don't have any Wydios badges yet."),
            this->contentWidget_));
        return;
    }

    const auto needle = this->searchQuery_.trimmed();
    const int gridColumns = this->badgeGridColumns();
    auto *gridWidget = new QWidget(this->contentWidget_);
    auto *grid = new QGridLayout(gridWidget);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(BADGE_GRID_SPACING);

    int row = 0;
    int col = 0;
    const auto next = [&] {
        if (++col >= gridColumns)
        {
            col = 0;
            ++row;
        }
    };

    if (needle.isEmpty())
    {
        auto *noBadgeTile = new NoBadgeTileButton(gridWidget);
        noBadgeTile->setToolTip(QStringLiteral("No Wydios badge"));
        noBadgeTile->setEnabled(!this->actionInFlight_);
        noBadgeTile->setSelected(this->wydiosSelected_ <= 0);
        QObject::connect(noBadgeTile, &QPushButton::clicked, this, [this] {
            this->selectWydios(0, QStringLiteral("none"), {});
        });
        grid->addWidget(noBadgeTile, row, col);
        next();
    }

    int shown = 0;
    for (const auto &opt : std::as_const(this->wydiosBadges_))
    {
        if (!badgeMatchesSearch(opt.badge, needle))
        {
            continue;
        }
        auto *tile = new BadgeTileButton(opt.badge, gridWidget);
        const auto desc = opt.rawBadge.value(QStringLiteral("description"))
                              .toString()
                              .trimmed();
        if (!desc.isEmpty())
        {
            tile->setToolTip(
                QStringLiteral("%1\n%2").arg(opt.badge.title, desc));
        }
        tile->setSelected(this->wydiosSelected_ == opt.id);
        tile->setEnabled(!this->actionInFlight_);
        QObject::connect(tile, &QPushButton::clicked, this, [this, opt] {
            this->selectWydios(opt.id, opt.badge.title, opt.rawBadge);
        });
        grid->addWidget(tile, row, col);
        ++shown;
        next();
    }

    if (shown == 0 && !needle.isEmpty())
    {
        gridWidget->deleteLater();
        this->contentLayout_->addWidget(makeEmptyListLabel(
            QStringLiteral("No matching badges."), this->contentWidget_));
        return;
    }

    this->contentLayout_->addWidget(gridWidget);
}

void TwitchBadgePickerDialog::selectWydios(int badgeId, const QString &title,
                                           const QJsonObject &rawBadge)
{
    if (this->actionInFlight_)
    {
        return;
    }
    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (!account || account->isAnon())
    {
        return;
    }

    const auto userId = account->getUserId();
    const int prev = this->wydiosSelected_;
    QJsonObject prevRaw;
    if (prev > 0)
    {
        for (const auto &opt : std::as_const(this->wydiosBadges_))
        {
            if (opt.id == prev)
            {
                prevRaw = opt.rawBadge;
                break;
            }
        }
    }

    this->wydiosSelected_ = badgeId;
    if (auto *provider = getApp()->getWydiosBadges())
    {
        provider->setUserBadge(
            userId,
            badgeId > 0 && !rawBadge.isEmpty()
                ? WydiosBadges::makeBadgeFromJson(rawBadge)
                : nullptr);
    }
    this->actionInFlight_ = true;
    this->setStatus(QStringLiteral("Updating Wydios badge..."));
    this->rebuildContent();
    this->updatePreview();

    const QPointer<TwitchBadgePickerDialog> self = this;
    const QJsonObject body{
        {QStringLiteral("badge_id"),
         badgeId > 0 ? QJsonValue(badgeId) : QJsonValue(QJsonValue::Null)},
    };

    this->wydiosRequest(
        QStringLiteral("/user/cosmetics"), body,
        [self, userId, badgeId, title, rawBadge](const QJsonObject &data) {
            if (!self)
            {
                return;
            }
            const int activeId =
                data.value(QStringLiteral("activeBadgeId")).toInt(0);
            self->wydiosSelected_ = activeId;

            QJsonObject activeRaw;
            if (activeId > 0)
            {
                for (const auto &val :
                     data.value(QStringLiteral("badges")).toArray())
                {
                    if (!val.isObject())
                    {
                        continue;
                    }
                    const auto obj = val.toObject();
                    if (obj.value(QStringLiteral("id")).toInt(0) == activeId)
                    {
                        activeRaw = obj;
                        break;
                    }
                }
                if (activeRaw.isEmpty() && activeId == badgeId)
                {
                    activeRaw = rawBadge;
                }
            }

            if (auto *provider = getApp()->getWydiosBadges())
            {
                provider->setUserBadge(
                    userId,
                    !activeRaw.isEmpty()
                        ? WydiosBadges::makeBadgeFromJson(activeRaw)
                        : nullptr);
            }

            self->actionInFlight_ = false;
            self->setStatus({});
            if (self->channel_ != nullptr)
            {
                self->channel_->addSystemMessage(
                    activeId <= 0
                        ? QStringLiteral("Wydios badge hidden.")
                        : QStringLiteral("Wydios badge set to: %1").arg(title));
            }
            self->rebuildContent();
            self->updatePreview();
        },
        [self, userId, prev, prevRaw](const QString &error) {
            if (!self)
            {
                return;
            }
            self->actionInFlight_ = false;
            self->wydiosSelected_ = prev;
            if (auto *provider = getApp()->getWydiosBadges())
            {
                provider->setUserBadge(
                    userId,
                    prev > 0 && !prevRaw.isEmpty()
                        ? WydiosBadges::makeBadgeFromJson(prevRaw)
                        : nullptr);
            }
            self->setStatus(
                QStringLiteral("Could not change Wydios badge: %1").arg(error),
                true);
            self->rebuildContent();
            self->updatePreview();
        });
}

void TwitchBadgePickerDialog::loadJilChatBadges(bool force)
{
    if (this->jilChatLoading_ || (this->jilChatLoaded_ && !force))
    {
        return;
    }

    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (!account || account->isAnon())
    {
        this->setStatus("Log in to pick your JilChat badge.", true);
        return;
    }

    this->jilChatLoading_ = true;
    if (!this->jilChatLoaded_)
    {
        this->setStatus("Loading JilChat badges...");
    }

    const QPointer<TwitchBadgePickerDialog> self = this;
    const auto fail = [self](const NetworkResult &result) {
        if (!self)
        {
            return;
        }
        self->jilChatLoading_ = false;
        self->setStatus(QStringLiteral("Could not load JilChat badges: %1")
                            .arg(result.formatError()),
                        true);
        self->rebuildContent();
    };

    // All badges first, then which ones the user owns and shows. Both lists
    // are public; no login is sent here.
    NetworkRequest(QString::fromLatin1(JILCHAT_ALL_BADGES_URL))
        .timeout(15000)
        .onSuccess([self, fail,
                    userId = account->getUserId()](const NetworkResult &all) {
            if (!self)
            {
                return;
            }
            const auto allBadges = all.parseJsonArray();

            NetworkRequest(
                QString::fromLatin1(JILCHAT_USER_BADGES_URL).arg(userId))
                .timeout(15000)
                .onSuccess([self, allBadges](const NetworkResult &result) {
                    if (!self)
                    {
                        return;
                    }
                    const auto makeOption = [](const QJsonObject &badge,
                                               const QString &badgeId,
                                               bool owned) {
                        const auto slug = badge.value("slug").toString();
                        const auto image = badge.value("image_url").toString();
                        return JilChatBadgeOption{
                            .badge =
                                {
                                    .id = slug,
                                    .setID = slug,
                                    .title = badge.value("name").toString(slug),
                                    .image1x = image,
                                    .image2x = image,
                                    .image4x = image,
                                },
                            .badgeId = badgeId,
                            .owned = owned,
                        };
                    };

                    // The user's badges, by slug.
                    QHash<QString, QJsonObject> owned;
                    self->jilChatSelected_.clear();
                    const auto ownedBadges = result.parseJsonArray();
                    for (const auto &value : ownedBadges)
                    {
                        const auto badge = value.toObject();
                        const auto slug = badge.value("slug").toString();
                        if (slug.isEmpty())
                        {
                            continue;
                        }
                        owned.insert(slug, badge);
                        // `visible` is the older name of `active`.
                        if (badge.value("active").toBool(
                                badge.value("visible").toBool()))
                        {
                            self->jilChatSelected_ = slug;
                        }
                    }

                    self->jilChatBadges_.clear();
                    QSet<QString> listed;
                    for (const auto &value : allBadges)
                    {
                        const auto badge = value.toObject();
                        const auto slug = badge.value("slug").toString();
                        if (slug.isEmpty() ||
                            badge.value("image_url").toString().isEmpty())
                        {
                            continue;
                        }
                        listed.insert(slug);
                        const auto mine = owned.constFind(slug);
                        self->jilChatBadges_.push_back(
                            mine == owned.constEnd()
                                ? makeOption(badge,
                                             badge.value("id").toString(),
                                             false)
                                : makeOption(badge,
                                             mine->value("badge_id").toString(),
                                             true));
                    }
                    // Whatever the user owns that the list of all badges
                    // doesn't have.
                    for (const auto &value : ownedBadges)
                    {
                        const auto badge = value.toObject();
                        const auto slug = badge.value("slug").toString();
                        if (!slug.isEmpty() && !listed.contains(slug) &&
                            !badge.value("image_url").toString().isEmpty())
                        {
                            self->jilChatBadges_.push_back(makeOption(
                                badge, badge.value("badge_id").toString(),
                                true));
                        }
                    }

                    // The user's badges first; the milestones after the
                    // others, by their months.
                    std::ranges::stable_sort(
                        self->jilChatBadges_, [](const auto &a, const auto &b) {
                            if (a.owned != b.owned)
                            {
                                return a.owned;
                            }
                            return jilChatMilestoneMonths(a.badge.id) <
                                   jilChatMilestoneMonths(b.badge.id);
                        });

                    self->jilChatLoading_ = false;
                    self->jilChatLoaded_ = true;
                    if (!self->statusIsError_)
                    {
                        self->setStatus({});
                    }
                    self->rebuildContent();
                })
                .onError(fail)
                .execute();
        })
        .onError(fail)
        .execute();
}

void TwitchBadgePickerDialog::rebuildJilChatBadges()
{
    if (!this->jilChatLoaded_)
    {
        return;
    }

    const auto needle = this->searchQuery_.trimmed();
    auto *label = new QLabel("JilChat badge", this->contentWidget_);
    label->setObjectName("TwitchBadgePickerSectionLabel");
    this->contentLayout_->addWidget(label);

    const int gridColumns = this->badgeGridColumns();
    auto *gridWidget = new QWidget(this->contentWidget_);
    auto *grid = new QGridLayout(gridWidget);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(BADGE_GRID_SPACING);

    int row = 0;
    int col = 0;
    const auto next = [&] {
        if (++col >= gridColumns)
        {
            col = 0;
            ++row;
        }
    };

    if (needle.isEmpty())
    {
        auto *noBadgeTile = new NoBadgeTileButton(gridWidget);
        noBadgeTile->setToolTip(QStringLiteral("No JilChat badge"));
        noBadgeTile->setEnabled(!this->actionInFlight_);
        noBadgeTile->setSelected(this->jilChatSelected_.isEmpty());
        QObject::connect(noBadgeTile, &QPushButton::clicked, this, [this] {
            this->selectJilChat({});
        });
        grid->addWidget(noBadgeTile, row, col);
        next();
    }

    int shown = 0;
    for (const auto &option : std::as_const(this->jilChatBadges_))
    {
        if (!badgeMatchesSearch(option.badge, needle))
        {
            continue;
        }

        auto *tile = new BadgeTileButton(option.badge, gridWidget);
        tile->setSelected(option.badge.id == this->jilChatSelected_);
        if (option.owned)
        {
            tile->setEnabled(!this->actionInFlight_);
            QObject::connect(tile, &QPushButton::clicked, this,
                             [this, slug = option.badge.id] {
                                 this->selectJilChat(slug);
                             });
        }
        else
        {
            // Not unlocked: shown dimmed, to see what there is.
            tile->setEnabled(false);
            tile->setToolTip(option.badge.title + QStringLiteral(" (locked)"));
            auto *dim = new QGraphicsOpacityEffect(tile);
            dim->setOpacity(0.35);
            tile->setGraphicsEffect(dim);
        }
        grid->addWidget(tile, row, col);
        ++shown;
        next();
    }

    if (shown == 0 && !needle.isEmpty())
    {
        delete gridWidget;
        this->contentLayout_->addWidget(makeEmptyListLabel(
            QStringLiteral("No matching badges."), this->contentWidget_));
        return;
    }

    this->contentLayout_->addWidget(gridWidget);
}

void TwitchBadgePickerDialog::rebuildBluzyrinoBadges()
{
    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (!account || account->isAnon())
    {
        this->contentLayout_->addWidget(makeEmptyListLabel(
            QStringLiteral("Log in to pick your Bluzyrino badges."),
            this->contentWidget_));
        return;
    }

    auto *bluzyrino = getApp()->getBluzyrinoBadges();
    const auto catalog = bluzyrino->catalog();
    if (catalog.empty())
    {
        // The registry is read shortly after the start and then again and
        // again; the tab is filled once it's there.
        bluzyrino->loadBluzyrinoBadges();
        this->contentLayout_->addWidget(
            makeEmptyListLabel(QStringLiteral("Loading Bluzyrino badges..."),
                               this->contentWidget_));
        return;
    }

    const auto userId = account->getUserId();
    const auto owned = bluzyrino->availableBadgeIds(userId);
    const auto isOwned = [&owned](const QString &id) {
        return std::ranges::find(owned, id) != owned.end();
    };
    const auto donor = QStringLiteral("donor");

    // The donor badge shown in chat: the picked one, else the first owned.
    auto selected = bluzyrino->selectedDonor(userId);
    if (!this->bluzyrinoPending_.isEmpty())
    {
        if (selected == this->bluzyrinoPending_)
        {
            this->bluzyrinoPending_.clear();
        }
        else
        {
            selected = this->bluzyrinoPending_;
        }
    }
    QString firstOwnedDonor;
    for (const auto &badge : catalog)
    {
        if (badge.category == donor && isOwned(badge.id))
        {
            firstOwnedDonor = badge.id;
            break;
        }
    }
    // Hidden for everyone: nothing is picked, any tier shows it again
    const bool donorHidden = selected == NO_DONOR_BADGE;
    if (!donorHidden && (selected.isEmpty() || !isOwned(selected)))
    {
        selected = firstOwnedDonor;
    }

    if (bluzyrino->ownsFounder(userId))
    {
        const auto scale = this->scale();
        auto *founderButton = new BadgePickerToggleSwitch(this->contentWidget_);
        founderButton->setChecked(
            getSettings()->bluzyrinoFounderVisible.getValue());
        founderButton->updateMetrics(scale);
        QObject::connect(
            founderButton, &QPushButton::clicked, this, [](bool checked) {
                getSettings()->bluzyrinoFounderVisible.setValue(checked);
                getApp()->getBluzyrinoBadges()->setFounderVisible(checked);
            });
        this->contentLayout_->addWidget(
            makeSettingRow("Show my Founder badge to other Bluzyrino users",
                           founderButton, this->contentWidget_, scale));
    }

    const auto needle = this->searchQuery_.trimmed();
    const int gridColumns = this->badgeGridColumns();
    int shown = 0;
    const auto addSection = [&](const QString &title, const QString &category,
                                bool pickable) {
        QWidget *gridWidget = nullptr;
        QGridLayout *grid = nullptr;
        int index = 0;
        const auto startGrid = [&] {
            auto *label = new QLabel(title, this->contentWidget_);
            label->setObjectName("TwitchBadgePickerSectionLabel");
            this->contentLayout_->addWidget(label);

            gridWidget = new QWidget(this->contentWidget_);
            grid = new QGridLayout(gridWidget);
            grid->setContentsMargins(0, 0, 0, 0);
            grid->setSpacing(BADGE_GRID_SPACING);
        };

        // Wearing no donor badge, saved on the registry so nobody sees one
        if (pickable && !firstOwnedDonor.isEmpty() && needle.isEmpty())
        {
            startGrid();
            auto *noneTile = new NoBadgeTileButton(gridWidget);
            noneTile->setToolTip(QStringLiteral("No Bluzyrino badge"));
            noneTile->setSelected(donorHidden);
            noneTile->setEnabled(!this->actionInFlight_);
            if (!donorHidden)
            {
                QObject::connect(noneTile, &QPushButton::clicked, this, [this] {
                    this->selectBluzyrino(NO_DONOR_BADGE.toString(),
                                          QStringLiteral("No donor badge"));
                });
            }
            grid->addWidget(noneTile, 0, 0);
            ++index;
        }

        for (const auto &badge : catalog)
        {
            if (badge.category != category || !badge.emote)
            {
                continue;
            }

            GqlBadge tileBadge;
            tileBadge.id = badge.id;
            tileBadge.setID = badge.id;
            tileBadge.title = badge.emote->tooltip.string;
            tileBadge.image1x = badge.emote->images.getImage1()->url().string;
            tileBadge.image2x = badge.emote->images.getImage2()->url().string;
            tileBadge.image4x = badge.emote->images.getImage3()->url().string;
            if (!badgeMatchesSearch(tileBadge, needle))
            {
                continue;
            }

            if (grid == nullptr)
            {
                startGrid();
            }

            auto *tile = new BadgeTileButton(tileBadge, gridWidget);
            if (!isOwned(badge.id))
            {
                // Not unlocked: shown dimmed, to see what there is.
                tile->setEnabled(false);
                tile->setToolTip(tileBadge.title + QStringLiteral(" (locked)"));
                auto *dim = new QGraphicsOpacityEffect(tile);
                dim->setOpacity(0.35);
                tile->setGraphicsEffect(dim);
            }
            else if (pickable)
            {
                tile->setSelected(badge.id == selected);
                tile->setEnabled(!this->actionInFlight_);
                if (badge.id != selected)
                {
                    QObject::connect(
                        tile, &QPushButton::clicked, this,
                        [this, id = badge.id, name = tileBadge.title] {
                            this->selectBluzyrino(id, name);
                        });
                }
            }
            else
            {
                // Owned and always shown; there is nothing to pick.
                tile->setCursor(Qt::ArrowCursor);
                tile->setFocusPolicy(Qt::NoFocus);
            }
            grid->addWidget(tile, index / gridColumns, index % gridColumns);
            ++index;
            ++shown;
        }

        if (gridWidget != nullptr)
        {
            this->contentLayout_->addWidget(gridWidget);
        }
    };

    addSection(QStringLiteral("Donor badge"), donor, true);
    addSection(QStringLiteral("Special badges (always shown)"),
               QStringLiteral("special"), false);

    if (shown == 0)
    {
        this->contentLayout_->addWidget(makeEmptyListLabel(
            needle.isEmpty() ? QStringLiteral("No Bluzyrino badges available.")
                             : QStringLiteral("No matching badges."),
            this->contentWidget_));
    }
}

void TwitchBadgePickerDialog::selectBluzyrino(const QString &badgeId,
                                              const QString &title)
{
    if (this->actionInFlight_)
    {
        return;
    }

    this->actionInFlight_ = true;
    this->bluzyrinoPending_ = badgeId;
    this->setStatus({});
    this->rebuildContent();

    QPointer<TwitchBadgePickerDialog> self = this;
    getApp()->getBluzyrinoBadges()->setDonorSelection(badgeId, [self, title](
                                                                   bool ok) {
        if (!self)
        {
            return;
        }
        self->actionInFlight_ = false;
        if (ok)
        {
            self->channel_->addSystemMessage(
                QStringLiteral("Bluzyrino badge set to: %1").arg(title));
        }
        else
        {
            self->bluzyrinoPending_.clear();
            self->setStatus(
                QStringLiteral("Could not change the Bluzyrino badge."), true);
        }
        self->rebuildContent();
    });
}

void TwitchBadgePickerDialog::selectJilChat(const QString &slug)
{
    if (slug == this->jilChatSelected_ || this->actionInFlight_)
    {
        return;
    }
    const auto account = getApp()->getAccounts()->twitch.getCurrent();
    if (!account || account->isAnon())
    {
        this->setStatus("Log in to pick your JilChat badge.", true);
        return;
    }

    QJsonObject body;
    QString name;
    if (slug.isEmpty())
    {
        body.insert("type", "none");
    }
    else
    {
        const auto option =
            std::ranges::find(this->jilChatBadges_, slug, [](const auto &o) {
                return o.badge.id;
            });
        if (option == this->jilChatBadges_.end())
        {
            return;
        }
        name = option->badge.title;
        if (const auto months = jilChatMilestoneMonths(slug); months >= 0)
        {
            body.insert("type", "milestone");
            body.insert("months", months);
        }
        else
        {
            body.insert("type", "custom");
            body.insert("badge_id", option->badgeId);
        }
    }

    const auto previous = this->jilChatSelected_;
    this->jilChatSelected_ = slug;
    this->actionInFlight_ = true;
    this->setStatus({});
    this->rebuildContent();

    const QPointer<TwitchBadgePickerDialog> self = this;
    // JilChat checks the Twitch login with Twitch and takes the user from
    // there, so the token and the client it was made for go along.
    NetworkRequest(QString::fromLatin1(JILCHAT_ACTIVE_BADGE_URL),
                   NetworkRequestType::Put)
        .header("Authorization", "Bearer " + account->getOAuthToken().toUtf8())
        .header("Client-Id", account->getOAuthClient().toUtf8())
        .header("Accept", "application/json")
        .json(body)
        .timeout(15000)
        .onSuccess([self, name](const NetworkResult &) {
            if (!self)
            {
                return;
            }
            self->actionInFlight_ = false;
            self->channel_->addSystemMessage(
                name.isEmpty()
                    ? QStringLiteral("JilChat badge cleared.")
                    : QStringLiteral("JilChat badge set to: %1").arg(name));
            self->loadJilChatBadges(true);
            // The badges shown in chat.
            getApp()->getJilChatBadges()->loadJilChatBadges();
        })
        .onError([self, previous](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            self->actionInFlight_ = false;
            self->jilChatSelected_ = previous;

            QString message;
            if (result.status() == 401)
            {
                message = QStringLiteral(
                    "JilChat didn't accept your Twitch login. Log in to "
                    "Twitch again and retry.");
            }
            else if (result.status() == 403)
            {
                message = QStringLiteral(
                    "Not allowed: changing the badge needs JilChat Pro, and "
                    "the badge has to be one of yours.");
            }
            else if (result.status() == 404)
            {
                message = QStringLiteral(
                    "There is no JilChat account for this Twitch account.");
            }
            else if (result.status() == 429)
            {
                message = QStringLiteral(
                    "Too many badge changes. Try again in a minute.");
            }
            else
            {
                message =
                    QStringLiteral("Could not change the JilChat badge: %1")
                        .arg(result.formatError());
            }
            self->setStatus(message, true);
            self->rebuildContent();
        })
        .execute();
}

void TwitchBadgePickerDialog::selectMoltorino(const QString &badgeId)
{
    const auto token = this->authTokenOrMessage();
    if (token.isEmpty())
    {
        return;
    }

    // Keep the order and hidden badges, only change the selection.
    const auto &profile = this->moltorinoProfile_;
    QJsonObject body{
        {"revision", profile.value("revision")},
        {"layoutSchemaVersion", profile.value("layoutSchemaVersion").toInt(1)},
        {"order", profile.value("order").toArray()},
        {"hidden", profile.value("hidden").toArray()},
        {"selectedBadge", badgeId.isEmpty() ? QJsonValue(QJsonValue::Null)
                                            : QJsonValue(badgeId)},
        {"badgeSelectionExplicit", true},
    };

    const auto previous = this->moltorinoSelected_;
    this->moltorinoSelected_ = badgeId;
    this->actionInFlight_ = true;
    this->rebuildContent();

    const QPointer<TwitchBadgePickerDialog> self = this;
    NetworkRequest(QString::fromLatin1(MOLTORINO_PROFILE_URL),
                   NetworkRequestType::Put)
        .header("Authorization", "OAuth " + token.toUtf8())
        .header("Accept", "application/json")
        .json(body)
        .timeout(15000)
        .onSuccess([self, badgeId](const NetworkResult &) {
            if (!self)
            {
                return;
            }
            self->actionInFlight_ = false;
            self->channel_->addSystemMessage(
                badgeId.isEmpty() ? QStringLiteral("Moltorino badge cleared.")
                                  : QStringLiteral("Moltorino badge set to: %1")
                                        .arg(badgeId));
            // New revision for the next change; badges for the chat.
            self->loadMoltorinoBadges(true);
            getApp()->getMoltorinoSupporterBadges()->refreshNow();
        })
        .onError([self, previous](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            self->actionInFlight_ = false;
            self->moltorinoSelected_ = previous;
            self->setStatus(
                QStringLiteral("Could not change the Moltorino badge: %1")
                    .arg(result.formatError()),
                true);
            // The profile may have changed elsewhere; load it again.
            self->moltorinoLoaded_ = false;
            self->loadMoltorinoBadges(true);
        })
        .execute();
}

void TwitchBadgePickerDialog::sevenTvRequest(
    const QString &query, const QJsonObject &variables,
    const std::function<void(const QJsonObject &)> &onData,
    const std::function<void(const QString &)> &onError)
{
    const QPointer<TwitchBadgePickerDialog> self = this;
    NetworkRequest(QString::fromLatin1(SEVENTV_GQL_URL),
                   NetworkRequestType::Post)
        .header("Authorization", "Bearer " + this->sevenTvToken_.toUtf8())
        .json(QJsonObject{{"query", query}, {"variables", variables}})
        .timeout(15000)
        .onSuccess([self, onData, onError](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            const auto root = result.parseJson();
            const auto errors = root.value("errors").toArray();
            if (!errors.isEmpty())
            {
                onError(errors.first().toObject().value("message").toString(
                    QStringLiteral("7TV rejected the request")));
                return;
            }
            onData(root.value("data").toObject());
        })
        .onError([self, onError](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            if (result.status() == 401)
            {
                onError(QStringLiteral(
                    "Your 7TV connection expired. Connect it again."));
                return;
            }
            onError(result.formatError());
        })
        .execute();
}

void TwitchBadgePickerDialog::loadSevenTv(bool force)
{
    if (this->sevenTvLoading_ || (this->sevenTvLoaded_ && !force))
    {
        return;
    }

    const auto twitchUserId =
        getApp()->getAccounts()->twitch.getCurrent()->getUserId();

    // The token is read from the credential store once.
    if (!this->sevenTvTokenRead_)
    {
        this->sevenTvLoading_ = true;
        this->setStatus("Loading 7TV...");
        this->rebuildContent();
        Credentials::instance().get(
            QString::fromLatin1(SEVENTV_CREDENTIAL_PROVIDER), twitchUserId,
            this, [this](const QString &token) {
                this->sevenTvTokenRead_ = true;
                this->sevenTvToken_ = token;
                this->sevenTvLoading_ = false;
                this->setStatus({});
                this->loadSevenTv(true);
            });
        return;
    }

    if (this->sevenTvToken_.isEmpty())
    {
        this->rebuildContent();
        return;
    }

    this->sevenTvLoading_ = true;
    this->setStatus("Loading 7TV badges...");
    this->rebuildContent();

    const QPointer<TwitchBadgePickerDialog> self = this;
    this->sevenTvRequest(
        QString::fromLatin1(SEVENTV_INVENTORY_QUERY), {},
        [self, twitchUserId](const QJsonObject &data) {
            self->sevenTvLoading_ = false;
            const auto me =
                data.value("users").toObject().value("me").toObject();

            // Only use a 7TV account that belongs to the current Twitch
            // account.
            bool sameAccount = false;
            const auto connections = me.value("connections").toArray();
            for (const auto &value : connections)
            {
                const auto connection = value.toObject();
                if (connection.value("platform")
                            .toString()
                            .compare("TWITCH", Qt::CaseInsensitive) == 0 &&
                    connection.value("platformId").toString() == twitchUserId)
                {
                    sameAccount = true;
                }
            }
            if (me.isEmpty() || !sameAccount)
            {
                self->setStatus(
                    me.isEmpty()
                        ? QStringLiteral("7TV did not accept that token.")
                        : QStringLiteral("This 7TV connection belongs to a "
                                         "different Twitch account."),
                    true);
                self->rebuildContent();
                return;
            }

            self->sevenTvUserId_ = me.value("id").toString();
            const auto style = me.value("style").toObject();
            self->sevenTvActiveBadge_ = style.value("activeBadgeId").toString();
            self->sevenTvActivePaint_ = style.value("activePaintId").toString();

            const auto inventory = me.value("inventory").toObject();
            self->sevenTvBadges_.clear();
            const auto inventoryBadges = inventory.value("badges").toArray();
            for (const auto &value : inventoryBadges)
            {
                const auto badge = value.toObject()
                                       .value("to")
                                       .toObject()
                                       .value("badge")
                                       .toObject();
                const auto id = badge.value("id").toString();
                if (id.isEmpty())
                {
                    continue;
                }
                // Images come in scales 1 to 4.
                std::array<QString, 4> images;
                const auto imageList = badge.value("images").toArray();
                for (const auto &imageValue : imageList)
                {
                    const auto image = imageValue.toObject();
                    const auto scale = image.value("scale").toInt();
                    const auto url = image.value("url").toString();
                    if (scale < 1 || scale > 4)
                    {
                        continue;
                    }
                    auto &slot = images.at(static_cast<size_t>(scale - 1));
                    if (slot.isEmpty() || url.endsWith(".webp"))
                    {
                        slot = url;
                    }
                }
                self->sevenTvBadges_.push_back({
                    .id = id,
                    .setID = id,
                    .title = badge.value("name").toString(),
                    .image1x = images[0],
                    .image2x = images[1],
                    .image4x = images[3].isEmpty() ? images[2] : images[3],
                });
            }

            self->sevenTvPaints_.clear();
            const auto inventoryPaints = inventory.value("paints").toArray();
            for (const auto &value : inventoryPaints)
            {
                const auto paint = value.toObject()
                                       .value("to")
                                       .toObject()
                                       .value("paint")
                                       .toObject();
                const auto id = paint.value("id").toString();
                if (!id.isEmpty())
                {
                    self->sevenTvPaints_.push_back(
                        {.id = id, .name = paint.value("name").toString()});
                }
            }

            self->sevenTvLoaded_ = true;
            self->setStatus({});
            self->rebuildContent();
            self->loadSevenTvPaintData();
        },
        [self](const QString &error) {
            self->sevenTvLoading_ = false;
            self->setStatus(error, true);
            self->rebuildContent();
        });
}

void TwitchBadgePickerDialog::loadSevenTvPaintData()
{
    QJsonArray missing;
    for (const auto &paint : std::as_const(this->sevenTvPaints_))
    {
        if (!getApp()->getSeventvPaints()->getPaintById(paint.id))
        {
            missing.append(paint.id);
        }
    }
    if (missing.isEmpty())
    {
        return;
    }

    const QPointer<TwitchBadgePickerDialog> self = this;
    NetworkRequest(QString::fromLatin1(SEVENTV_V3_GQL_URL),
                   NetworkRequestType::Post)
        .json(QJsonObject{
            {"query", QString::fromLatin1(SEVENTV_PAINTS_QUERY)},
            {"variables", QJsonObject{{"list", missing}}},
        })
        .timeout(15000)
        .onSuccess([self](const NetworkResult &result) {
            const auto paints = result.parseJson()
                                    .value("data")
                                    .toObject()
                                    .value("cosmetics")
                                    .toObject()
                                    .value("paints")
                                    .toArray();
            for (const auto &paint : paints)
            {
                getApp()->getSeventvPaints()->addPaint(paint.toObject());
            }
            if (self && self->view_ == View::SevenTvPaints)
            {
                self->rebuildContent();
            }
        })
        .execute();
}

void TwitchBadgePickerDialog::rebuildSevenTv()
{
    const bool paints = this->view_ == View::SevenTvPaints;
    const bool connected = !this->sevenTvToken_.isEmpty();

    // Title, hint and the connect button, like in Moltorino.
    auto *headerRow = new QWidget(this->contentWidget_);
    auto *header = new QHBoxLayout(headerRow);
    header->setContentsMargins(0, 0, 0, 0);
    auto *texts = new QVBoxLayout();
    texts->setSpacing(0);
    auto *title =
        new QLabel(paints ? "7TV paint" : "7TV badge", this->contentWidget_);
    title->setObjectName("TwitchBadgePickerSectionLabel");
    texts->addWidget(title);
    QString hintText;
    if (connected)
    {
        hintText = paints ? "Choose one of your 7TV paints."
                          : "Choose one of your 7TV badges.";
    }
    else
    {
        hintText = paints ? "Connect 7TV to choose a paint."
                          : "Connect 7TV to choose a badge.";
    }
    auto *hint = new QLabel(hintText, this->contentWidget_);
    hint->setWordWrap(true);
    texts->addWidget(hint);
    header->addLayout(texts, 1);
    auto *connectButton =
        new QPushButton(connected ? "Disconnect" : "Connect", headerRow);
    connectButton->setCursor(Qt::PointingHandCursor);
    connectButton->setEnabled(!this->sevenTvLoading_ && !this->actionInFlight_);
    QObject::connect(connectButton, &QPushButton::clicked, this,
                     [this, connected] {
                         // Later: both rebuild the content, which deletes this
                         // button.
                         QTimer::singleShot(0, this, [this, connected] {
                             if (connected)
                             {
                                 this->disconnectSevenTv();
                             }
                             else
                             {
                                 this->connectSevenTv();
                             }
                         });
                     });
    header->addWidget(connectButton, 0, Qt::AlignTop);
    this->contentLayout_->addWidget(headerRow);

    if (!connected || this->sevenTvLoading_ || !this->sevenTvLoaded_)
    {
        return;
    }

    const auto needle = this->searchQuery_.trimmed();

    if (paints)
    {
        // Your name in each paint, two per row.
        auto user = getApp()->getAccounts()->twitch.getCurrent();
        const auto userName = user->getUserName();
        auto userColor = user->color();
        if (!userColor.isValid())
        {
            userColor = this->theme->window.text;
        }

        auto *list = new QWidget(this->contentWidget_);
        auto *paintGrid = new QGridLayout(list);
        paintGrid->setContentsMargins(0, 0, 0, 0);
        paintGrid->setSpacing(BADGE_GRID_SPACING);
        constexpr int paintColumns = 2;
        int paintIndex = 0;
        const auto addPaint = [&](const QString &id, const QString &name) {
            auto *tile =
                new PaintTileButton(id, name, userName, userColor, list);
            tile->setSelected(id == this->sevenTvActivePaint_);
            tile->setEnabled(!this->actionInFlight_);
            QObject::connect(tile, &QPushButton::clicked, this, [this, id] {
                this->selectSevenTv(true, id);
            });
            paintGrid->addWidget(tile, paintIndex / paintColumns,
                                 paintIndex % paintColumns);
            ++paintIndex;
        };
        if (needle.isEmpty())
        {
            addPaint({}, "No paint");
        }
        int shown = 0;
        for (const auto &paint : std::as_const(this->sevenTvPaints_))
        {
            if (paint.name.contains(needle, Qt::CaseInsensitive))
            {
                addPaint(paint.id, paint.name);
                ++shown;
            }
        }
        if (shown == 0 && !needle.isEmpty())
        {
            this->contentLayout_->addWidget(makeEmptyListLabel(
                QStringLiteral("No matching paints."), this->contentWidget_));
            return;
        }
        this->contentLayout_->addWidget(list);
        return;
    }

    const int gridColumns = this->badgeGridColumns();
    auto *gridWidget = new QWidget(this->contentWidget_);
    auto *grid = new QGridLayout(gridWidget);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(BADGE_GRID_SPACING);
    int row = 0;
    int col = 0;
    const auto next = [&] {
        if (++col >= gridColumns)
        {
            col = 0;
            ++row;
        }
    };

    if (needle.isEmpty())
    {
        auto *noBadgeTile = new NoBadgeTileButton(gridWidget);
        noBadgeTile->setToolTip("No 7TV badge");
        noBadgeTile->setEnabled(!this->actionInFlight_);
        noBadgeTile->setSelected(this->sevenTvActiveBadge_.isEmpty());
        QObject::connect(noBadgeTile, &QPushButton::clicked, this, [this] {
            this->selectSevenTv(false, {});
        });
        grid->addWidget(noBadgeTile, row, col);
        next();
    }

    int shown = 0;
    for (const auto &badge : std::as_const(this->sevenTvBadges_))
    {
        if (!badgeMatchesSearch(badge, needle))
        {
            continue;
        }
        auto *tile = new BadgeTileButton(badge, gridWidget);
        tile->setEnabled(!this->actionInFlight_);
        tile->setSelected(badge.id == this->sevenTvActiveBadge_);
        QObject::connect(tile, &QPushButton::clicked, this,
                         [this, id = badge.id] {
                             this->selectSevenTv(false, id);
                         });
        grid->addWidget(tile, row, col);
        ++shown;
        next();
    }

    if (shown == 0 && !needle.isEmpty())
    {
        this->contentLayout_->addWidget(makeEmptyListLabel(
            QStringLiteral("No matching badges."), this->contentWidget_));
        return;
    }
    this->contentLayout_->addWidget(gridWidget);
}

std::optional<QString> TwitchBadgePickerDialog::askForToken(
    const QString &service, const QString &command, const QString &site,
    const QString &steps, const QString &placeholder)
{
    // The popup deletes itself when it loses focus, which the connect window
    // takes. Keep it open while the connect window is shown.
    const auto deactivateAction = this->windowDeactivateAction;
    this->windowDeactivateAction = WindowDeactivateAction::Nothing;
    const QPointer<TwitchBadgePickerDialog> self = this;

    QDialog dialog;
    dialog.setWindowTitle(QStringLiteral("Connect %1").arg(service));
    auto *layout = new QVBoxLayout(&dialog);
    auto *intro = new QLabel(
        !steps.isEmpty()
            ? steps
            : QStringLiteral(
                  "1. Click \"Copy command\" and open %1 while signed in.\n"
                  "2. Run the copied command in its browser console (F12).\n"
                  "3. Paste the copied token below.\n\n"
                  "Your %1 token stays on this device.")
                  .arg(service),
        &dialog);
    intro->setWordWrap(true);
    layout->addWidget(intro);

    auto *copyButton = new QPushButton(
        command.isEmpty()
            ? QStringLiteral("Open %1").arg(service)
            : QStringLiteral("Copy command and open %1").arg(service),
        &dialog);
    QObject::connect(copyButton, &QPushButton::clicked, &dialog,
                     [command, site] {
                         if (!command.isEmpty())
                         {
                             crossPlatformCopy(command);
                         }
                         QDesktopServices::openUrl(QUrl(site));
                     });
    layout->addWidget(copyButton);

    auto *tokenInput = new QLineEdit(&dialog);
    tokenInput->setPlaceholderText(placeholder.isEmpty()
                                       ? QStringLiteral("%1 token").arg(service)
                                       : placeholder);
    tokenInput->setEchoMode(QLineEdit::Password);
    layout->addWidget(tokenInput);

    auto *buttons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog,
                     &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog,
                     &QDialog::reject);
    layout->addWidget(buttons);

    const auto accepted = dialog.exec() == QDialog::Accepted;
    if (!self)
    {
        return std::nullopt;
    }
    this->windowDeactivateAction = deactivateAction;
    this->activateWindow();
    if (!accepted)
    {
        return std::nullopt;
    }

    auto token = tokenInput->text().trimmed();
    if (token.size() >= 2 &&
        ((token.startsWith('"') && token.endsWith('"')) ||
         (token.startsWith('\'') && token.endsWith('\''))))
    {
        token = token.mid(1, token.size() - 2).trimmed();
    }
    if (token.isEmpty())
    {
        this->setStatus(QStringLiteral("Paste a valid %1 token.").arg(service),
                        true);
        this->rebuildContent();
        return std::nullopt;
    }
    return token;
}

void TwitchBadgePickerDialog::connectSevenTv()
{
    const QPointer<TwitchBadgePickerDialog> self = this;
    const auto token = this->askForToken(
        QStringLiteral("7TV"), QString::fromLatin1(SEVENTV_TOKEN_COMMAND),
        QStringLiteral("https://7tv.app"));
    if (!self || !token)
    {
        return;
    }

    this->sevenTvToken_ = *token;
    this->sevenTvTokenRead_ = true;
    Credentials::instance().set(
        QString::fromLatin1(SEVENTV_CREDENTIAL_PROVIDER),
        getApp()->getAccounts()->twitch.getCurrent()->getUserId(), *token);
    this->setStatus({});
    this->loadSevenTv(true);
}

void TwitchBadgePickerDialog::disconnectSevenTv()
{
    Credentials::instance().erase(
        QString::fromLatin1(SEVENTV_CREDENTIAL_PROVIDER),
        getApp()->getAccounts()->twitch.getCurrent()->getUserId());
    this->sevenTvToken_.clear();
    this->sevenTvLoaded_ = false;
    this->sevenTvBadges_.clear();
    this->sevenTvPaints_.clear();
    this->setStatus({});
    this->rebuildContent();
}

void TwitchBadgePickerDialog::selectSevenTv(bool paint, const QString &id)
{
    if (this->sevenTvUserId_.isEmpty())
    {
        return;
    }

    auto &active =
        paint ? this->sevenTvActivePaint_ : this->sevenTvActiveBadge_;
    const auto previous = active;
    active = id;
    this->actionInFlight_ = true;
    this->rebuildContent();

    const auto value =
        id.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(id);
    const QPointer<TwitchBadgePickerDialog> self = this;
    this->sevenTvRequest(
        QString::fromLatin1(paint ? SEVENTV_SET_PAINT_MUTATION
                                  : SEVENTV_SET_BADGE_MUTATION),
        {{"id", this->sevenTvUserId_}, {paint ? "paintId" : "badgeId", value}},
        [self, paint, id](const QJsonObject &) {
            self->actionInFlight_ = false;
            QString name;
            if (paint)
            {
                for (const auto &p : std::as_const(self->sevenTvPaints_))
                {
                    if (p.id == id)
                    {
                        name = p.name;
                    }
                }
            }
            else
            {
                for (const auto &b : std::as_const(self->sevenTvBadges_))
                {
                    if (b.id == id)
                    {
                        name = b.title;
                    }
                }
            }
            const auto what =
                paint ? QStringLiteral("paint") : QStringLiteral("badge");
            if (id.isEmpty())
            {
                self->channel_->addSystemMessage(
                    QStringLiteral("7TV %1 removed.").arg(what));
            }
            else
            {
                self->channel_->addSystemMessage(
                    QStringLiteral("7TV %1 set to: %2").arg(what, name));
            }
            self->rebuildContent();
        },
        [self, paint, previous](const QString &error) {
            self->actionInFlight_ = false;
            (paint ? self->sevenTvActivePaint_ : self->sevenTvActiveBadge_) =
                previous;
            self->setStatus(error, true);
            self->rebuildContent();
        });
}

void TwitchBadgePickerDialog::loadJiltv(bool force)
{
    if (this->jiltvLoading_ || (this->jiltvLoaded_ && !force))
    {
        return;
    }

    this->jiltvLoading_ = true;
    this->setStatus("Loading JilTV...");
    this->rebuildContent();

    const QPointer<TwitchBadgePickerDialog> self = this;
    JiltvAuth::instance().load(this, [self] {
        if (!self)
        {
            return;
        }
        if (!JiltvAuth::instance().signedIn())
        {
            self->jiltvLoading_ = false;
            self->setStatus({});
            self->rebuildContent();
            return;
        }

        JiltvAuth::instance().graphql(
            QString::fromLatin1(JILTV_INVENTORY_QUERY), {},
            [self](const QJsonObject &data) {
                if (!self)
                {
                    return;
                }
                self->jiltvLoading_ = false;
                const auto user =
                    data.value("viewer").toObject().value("user").toObject();
                const auto idOf = [&](const char *key) {
                    return user.value(key).toObject().value("id").toString();
                };
                self->jiltvActivePaint_ = idOf("paint");
                self->jiltvActiveBadge_ = idOf("badge");
                self->jiltvActiveFrame_ = idOf("decoration");
                self->jiltvActiveFont_ = idOf("font");

                // Paints and fonts come as id and name.
                const auto readNamed = [&](const char *list, const char *key) {
                    const auto grants = user.value(list).toArray();
                    QVector<SevenTvPaint> out;
                    out.reserve(grants.size());
                    for (const auto &value : grants)
                    {
                        const auto item =
                            value.toObject().value(key).toObject();
                        const auto id = item.value("id").toString();
                        if (!id.isEmpty())
                        {
                            out.push_back(
                                {.id = id,
                                 .name = item.value("name").toString()});
                        }
                    }
                    return out;
                };
                self->jiltvPaints_ = readNamed("ownedPaints", "paint");
                self->jiltvFonts_ = readNamed("ownedFonts", "font");

                // Badges and frames come as one image each.
                const auto readImages = [](const QJsonArray &grants,
                                           const char *key) {
                    QVector<GqlBadge> out;
                    for (const auto &value : grants)
                    {
                        const auto item =
                            value.toObject().value(key).toObject();
                        const auto id = item.value("id").toString();
                        const auto image = item.value("imageUrl").toString();
                        if (id.isEmpty() || image.isEmpty())
                        {
                            continue;
                        }
                        out.push_back({
                            .id = id,
                            .setID = id,
                            .title = item.value("name").toString(),
                            .image1x = image,
                            .image2x = image,
                            .image4x = image,
                        });
                    }
                    return out;
                };
                self->jiltvBadges_ =
                    readImages(user.value("ownedBadges").toArray(), "badge");
                self->jiltvFrames_ = readImages(
                    user.value("ownedDecorations").toArray(), "decoration");

                self->jiltvLoaded_ = true;
                self->setStatus({});
                self->rebuildContent();
            },
            [self](const QString &error) {
                if (!self)
                {
                    return;
                }
                self->jiltvLoading_ = false;
                self->setStatus(error, true);
                self->rebuildContent();
            });
    });
}

void TwitchBadgePickerDialog::rebuildJiltv()
{
    const auto kind = this->view_;
    const bool connected = JiltvAuth::instance().signedIn();

    QString titleText;
    QString what;
    if (kind == View::JiltvPaints)
    {
        titleText = "JilTV paint";
        what = "paint";
    }
    else if (kind == View::JiltvBadges)
    {
        titleText = "JilTV badge";
        what = "badge";
    }
    else if (kind == View::JiltvFonts)
    {
        titleText = "JilTV font";
        what = "font";
    }
    else
    {
        titleText = "JilTV frame";
        what = "frame";
    }

    auto *headerRow = new QWidget(this->contentWidget_);
    auto *header = new QHBoxLayout(headerRow);
    header->setContentsMargins(0, 0, 0, 0);
    auto *texts = new QVBoxLayout();
    texts->setSpacing(0);
    auto *title = new QLabel(titleText, this->contentWidget_);
    title->setObjectName("TwitchBadgePickerSectionLabel");
    texts->addWidget(title);
    QString hintText;
    if (!connected)
    {
        hintText =
            QStringLiteral("Sign in with JilTV to choose a %1.").arg(what);
    }
    else if (kind == View::JiltvFrames)
    {
        hintText = "Choose the frame around your JilTV profile picture.";
    }
    else if (kind == View::JiltvFonts)
    {
        hintText = "Choose the font your name is written in. It goes with "
                   "any paint.";
    }
    else
    {
        hintText = QStringLiteral("Choose one of your JilTV %1s.").arg(what);
    }
    auto *hint = new QLabel(hintText, this->contentWidget_);
    hint->setWordWrap(true);
    texts->addWidget(hint);
    header->addLayout(texts, 1);
    auto *connectButton =
        new QPushButton(connected ? "Sign out" : "Sign in", headerRow);
    connectButton->setCursor(Qt::PointingHandCursor);
    connectButton->setEnabled(!this->jiltvLoading_ && !this->actionInFlight_);
    QObject::connect(connectButton, &QPushButton::clicked, this,
                     [this, connected] {
                         // Later: both rebuild the content, which deletes this
                         // button.
                         QTimer::singleShot(0, this, [this, connected] {
                             if (connected)
                             {
                                 this->signOutJiltv();
                             }
                             else
                             {
                                 this->signInJiltv();
                             }
                         });
                     });
    header->addWidget(connectButton, 0, Qt::AlignTop);
    this->contentLayout_->addWidget(headerRow);

    if (!connected || this->jiltvLoading_ || !this->jiltvLoaded_)
    {
        return;
    }

    const auto needle = this->searchQuery_.trimmed();

    if (kind == View::JiltvPaints || kind == View::JiltvFonts)
    {
        // Your name in each paint or font, two per row.
        const bool fonts = kind == View::JiltvFonts;
        auto user = getApp()->getAccounts()->twitch.getCurrent();
        const auto userName = user->getUserName();
        auto userColor = user->color();
        if (!userColor.isValid())
        {
            userColor = this->theme->window.text;
        }

        auto *list = new QWidget(this->contentWidget_);
        auto *paintGrid = new QGridLayout(list);
        paintGrid->setContentsMargins(0, 0, 0, 0);
        paintGrid->setSpacing(BADGE_GRID_SPACING);
        constexpr int paintColumns = 2;
        int paintIndex = 0;
        const auto addPaint = [&](const QString &id, const QString &name) {
            QPushButton *tile = nullptr;
            if (fonts)
            {
                // In the paint worn now: a font goes with any paint.
                auto *fontTile =
                    new FontTileButton(id, name, this->jiltvActivePaint_,
                                       userName, userColor, list);
                fontTile->setSelected(id == this->jiltvActiveFont_);
                tile = fontTile;
            }
            else
            {
                auto *paintTile = new PaintTileButton(id, name, userName,
                                                      userColor, list, true);
                paintTile->setSelected(id == this->jiltvActivePaint_);
                tile = paintTile;
            }
            tile->setEnabled(!this->actionInFlight_);
            QObject::connect(tile, &QPushButton::clicked, this,
                             [this, kind, id] {
                                 this->selectJiltv(kind, id);
                             });
            paintGrid->addWidget(tile, paintIndex / paintColumns,
                                 paintIndex % paintColumns);
            ++paintIndex;
        };
        if (needle.isEmpty())
        {
            addPaint({}, fonts ? "No font" : "No paint");
        }
        int shown = 0;
        for (const auto &item :
             std::as_const(fonts ? this->jiltvFonts_ : this->jiltvPaints_))
        {
            if (item.name.contains(needle, Qt::CaseInsensitive))
            {
                addPaint(item.id, item.name);
                ++shown;
            }
        }
        if (shown == 0 && !needle.isEmpty())
        {
            this->contentLayout_->addWidget(
                makeEmptyListLabel(QStringLiteral("No matching %1s.").arg(what),
                                   this->contentWidget_));
            return;
        }
        this->contentLayout_->addWidget(list);
        return;
    }

    const auto &items =
        kind == View::JiltvBadges ? this->jiltvBadges_ : this->jiltvFrames_;
    const auto &active = kind == View::JiltvBadges ? this->jiltvActiveBadge_
                                                   : this->jiltvActiveFrame_;

    const int gridColumns =
        this->badgeGridColumns(kind == View::JiltvFrames ? FRAME_TILE_SIZE : 0);
    auto *gridWidget = new QWidget(this->contentWidget_);
    auto *grid = new QGridLayout(gridWidget);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(BADGE_GRID_SPACING);
    int row = 0;
    int col = 0;
    const auto next = [&] {
        if (++col >= gridColumns)
        {
            col = 0;
            ++row;
        }
    };

    if (needle.isEmpty())
    {
        auto *noneTile =
            new NoBadgeTileButton(gridWidget, kind == View::JiltvFrames);
        noneTile->setToolTip(QStringLiteral("No JilTV %1").arg(what));
        noneTile->setEnabled(!this->actionInFlight_);
        noneTile->setSelected(active.isEmpty());
        QObject::connect(noneTile, &QPushButton::clicked, this, [this, kind] {
            this->selectJiltv(kind, {});
        });
        grid->addWidget(noneTile, row, col);
        next();
    }

    int shown = 0;
    for (const auto &item : items)
    {
        if (!badgeMatchesSearch(item, needle))
        {
            continue;
        }
        QPushButton *tile = nullptr;
        if (kind == View::JiltvFrames)
        {
            auto *frameTile = new FrameTileButton(
                item,
                [this] {
                    return this->ownAvatar_;
                },
                this->jiltvFrameImage(item.id), gridWidget);
            frameTile->setSelected(item.id == active);
            tile = frameTile;
        }
        else
        {
            auto *badgeTile = new BadgeTileButton(item, gridWidget);
            badgeTile->setSelected(item.id == active);
            tile = badgeTile;
        }
        tile->setEnabled(!this->actionInFlight_);
        QObject::connect(tile, &QPushButton::clicked, this,
                         [this, kind, id = item.id] {
                             this->selectJiltv(kind, id);
                         });
        grid->addWidget(tile, row, col);
        ++shown;
        next();
    }

    if (shown == 0 && !needle.isEmpty())
    {
        this->contentLayout_->addWidget(
            makeEmptyListLabel(QStringLiteral("No matching %1s.").arg(what),
                               this->contentWidget_));
        return;
    }
    this->contentLayout_->addWidget(gridWidget);
}

void TwitchBadgePickerDialog::signInJiltv()
{
    // The popup deletes itself when it loses focus, which the sign-in window
    // and the browser take. Keep it open meanwhile.
    const auto deactivateAction = this->windowDeactivateAction;
    this->windowDeactivateAction = WindowDeactivateAction::Nothing;
    const QPointer<TwitchBadgePickerDialog> self = this;

    QString failure;
    const bool accepted = showJiltvSignIn(nullptr, failure);
    if (!self)
    {
        return;
    }
    this->windowDeactivateAction = deactivateAction;
    this->activateWindow();
    if (!accepted)
    {
        if (!failure.isEmpty())
        {
            this->setStatus(failure, true);
            this->rebuildContent();
        }
        return;
    }

    this->setStatus({});
    this->loadJiltv(true);
    // Other clients see the personal emotes and cosmetics from now on
    Jiltv::instance().updatePresence();
}

ImagePtr TwitchBadgePickerDialog::jiltvFrameImage(const QString &id) const
{
    if (id.isEmpty())
    {
        return nullptr;
    }
    if (auto image = Jiltv::instance().frameById(id))
    {
        return image;
    }
    // Not in the catalog (yet): the image from the inventory
    for (const auto &frame : this->jiltvFrames_)
    {
        if (frame.id == id)
        {
            return Jiltv::frameImage(frame.image1x);
        }
    }
    return nullptr;
}

ImagePtr TwitchBadgePickerDialog::previewFrame() const
{
    // The one picked here once JilTV is loaded, else what JilTV says the
    // user wears
    if (this->jiltvLoaded_)
    {
        return this->jiltvFrameImage(this->jiltvActiveFrame_);
    }
    return Jiltv::instance().frame(
        getApp()->getAccounts()->twitch.getCurrent()->getUserName());
}

void TwitchBadgePickerDialog::loadOwnAvatar()
{
    const auto user = getApp()->getAccounts()->twitch.getCurrent();
    if (user->isAnon())
    {
        return;
    }
    const QPointer<TwitchBadgePickerDialog> self = this;
    getHelix()->getUserById(
        user->getUserId(),
        [self](const HelixUser &helixUser) {
            if (!self || helixUser.profileImageUrl.isEmpty())
            {
                return;
            }
            self->ownAvatar_ = Image::fromUrl(Url{helixUser.profileImageUrl});
            if (self->previewAvatar_ != nullptr)
            {
                self->previewAvatar_->update();
            }
            if (self->view_ == View::JiltvFrames)
            {
                self->rebuildContent();
            }
        },
        [] {});
}

void TwitchBadgePickerDialog::signOutJiltv()
{
    JiltvAuth::instance().signOut();
    this->jiltvLoaded_ = false;
    this->jiltvPaints_.clear();
    this->jiltvBadges_.clear();
    this->jiltvFrames_.clear();
    this->jiltvFonts_.clear();
    this->setStatus({});
    this->rebuildContent();
}

void TwitchBadgePickerDialog::selectJiltv(View kind, const QString &id)
{
    QString *active = &this->jiltvActiveFrame_;
    const char *mutation = JILTV_EQUIP_FRAME_MUTATION;
    QString what = QStringLiteral("frame");
    if (kind == View::JiltvPaints)
    {
        active = &this->jiltvActivePaint_;
        mutation = JILTV_EQUIP_PAINT_MUTATION;
        what = QStringLiteral("paint");
    }
    else if (kind == View::JiltvBadges)
    {
        active = &this->jiltvActiveBadge_;
        mutation = JILTV_EQUIP_BADGE_MUTATION;
        what = QStringLiteral("badge");
    }
    else if (kind == View::JiltvFonts)
    {
        active = &this->jiltvActiveFont_;
        mutation = JILTV_EQUIP_FONT_MUTATION;
        what = QStringLiteral("font");
    }

    const auto previous = *active;
    *active = id;
    this->actionInFlight_ = true;
    this->rebuildContent();

    QString name;
    if (kind == View::JiltvPaints || kind == View::JiltvFonts)
    {
        for (const auto &p :
             std::as_const(kind == View::JiltvFonts ? this->jiltvFonts_
                                                    : this->jiltvPaints_))
        {
            if (p.id == id)
            {
                name = p.name;
            }
        }
    }
    else
    {
        const auto &items =
            kind == View::JiltvBadges ? this->jiltvBadges_ : this->jiltvFrames_;
        for (const auto &item : items)
        {
            if (item.id == id)
            {
                name = item.title;
            }
        }
    }

    const auto value =
        id.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(id);
    const QPointer<TwitchBadgePickerDialog> self = this;
    JiltvAuth::instance().graphql(
        QString::fromLatin1(mutation), {{"id", value}},
        [self, id, what, name](const QJsonObject &) {
            if (!self)
            {
                return;
            }
            self->actionInFlight_ = false;
            // Show it here right away; others get it from the live
            // cosmetics updates.
            Jiltv::instance().setWorn(
                getApp()->getAccounts()->twitch.getCurrent()->getUserName(),
                self->jiltvActivePaint_, self->jiltvActiveBadge_,
                self->jiltvActiveFrame_, std::nullopt, std::nullopt,
                self->jiltvActiveFont_);
            self->updatePreview();
            if (id.isEmpty())
            {
                self->channel_->addSystemMessage(
                    QStringLiteral("JilTV %1 removed.").arg(what));
            }
            else
            {
                self->channel_->addSystemMessage(
                    QStringLiteral("JilTV %1 set to: %2").arg(what, name));
            }
            self->rebuildContent();
        },
        [self, kind, previous](const QString &error) {
            if (!self)
            {
                return;
            }
            self->actionInFlight_ = false;
            if (kind == View::JiltvPaints)
            {
                self->jiltvActivePaint_ = previous;
            }
            else if (kind == View::JiltvBadges)
            {
                self->jiltvActiveBadge_ = previous;
            }
            else if (kind == View::JiltvFonts)
            {
                self->jiltvActiveFont_ = previous;
            }
            else
            {
                self->jiltvActiveFrame_ = previous;
            }
            if (!JiltvAuth::instance().signedIn())
            {
                self->jiltvLoaded_ = false;
            }
            self->setStatus(error, true);
            self->rebuildContent();
        });
}

void TwitchBadgePickerDialog::dankChatRequest(
    const std::optional<QJsonObject> &put,
    const std::function<void(const QJsonObject &)> &onData,
    const std::function<void(const QString &)> &onError)
{
    const QPointer<TwitchBadgePickerDialog> self = this;
    auto request =
        NetworkRequest(QUrl(QString::fromLatin1(put ? DANKCHAT_BADGE_URL
                                                    : DANKCHAT_ACCOUNT_URL)),
                       put ? NetworkRequestType::Put : NetworkRequestType::Get)
            .header("Cookie", "q_session=" + this->dankChatCookie_.toUtf8())
            // the site's own requests send this; without it a signed out
            // request is sent to the Twitch login instead of being refused
            .header("X-Requested-With", "JavaScript")
            .header("Accept", "application/json")
            .timeout(15000);
    if (put)
    {
        request = std::move(request).json(*put);
    }
    std::move(request)
        .onSuccess([self, onData, onError](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            const auto account = result.parseJson();
            if (!account.contains(QStringLiteral("twitchId")))
            {
                // the login page instead of the account
                onError(QStringLiteral(
                    "Your DankChat login expired. Connect it again."));
                return;
            }
            onData(account);
        })
        .onError([self, onError](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            if (result.status() == 401 || result.status() == 499)
            {
                onError(QStringLiteral(
                    "Your DankChat login expired. Connect it again."));
                return;
            }
            const auto message = result.parseJson().value("message").toString();
            onError(message.isEmpty() ? result.formatError() : message);
        })
        .execute();
}

void TwitchBadgePickerDialog::applyDankChatAccount(const QJsonObject &account)
{
    this->dankChatBadges_.clear();
    const auto badges = account.value(QStringLiteral("badges")).toArray();
    for (const auto &value : badges)
    {
        const auto badge = value.toObject();
        this->dankChatBadges_.push_back({
            .id = badge.value(QStringLiteral("id")).toString(),
            .title = badge.value(QStringLiteral("title")).toString(),
            .url = badge.value(QStringLiteral("url")).toString(),
        });
    }
    const auto choice = account.value(QStringLiteral("choice")).toObject();
    const auto type = choice.value(QStringLiteral("type")).toString();
    if (type == u"badge")
    {
        this->dankChatChoice_ = QStringLiteral("badge:") +
                                choice.value(QStringLiteral("id")).toString();
    }
    else if (type == u"hidden")
    {
        this->dankChatChoice_ = QStringLiteral("hidden");
    }
    else
    {
        this->dankChatChoice_ = QStringLiteral("automatic");
    }
    this->dankChatLoaded_ = true;
}

void TwitchBadgePickerDialog::loadDankChat(bool force)
{
    if (this->dankChatLoading_ || (this->dankChatLoaded_ && !force))
    {
        return;
    }

    const auto twitchUserId =
        getApp()->getAccounts()->twitch.getCurrent()->getUserId();

    // The cookie is read from the credential store once.
    if (!this->dankChatCookieRead_)
    {
        this->dankChatLoading_ = true;
        this->setStatus("Loading DankChat...");
        this->rebuildContent();
        Credentials::instance().get(
            QString::fromLatin1(DANKCHAT_CREDENTIAL_PROVIDER), twitchUserId,
            this, [this](const QString &cookie) {
                this->dankChatCookieRead_ = true;
                this->dankChatCookie_ = cookie;
                this->dankChatLoading_ = false;
                this->setStatus({});
                this->loadDankChat(true);
            });
        return;
    }

    if (this->dankChatCookie_.isEmpty())
    {
        this->rebuildContent();
        return;
    }

    this->dankChatLoading_ = true;
    this->setStatus("Loading DankChat badges...");
    this->rebuildContent();
    this->dankChatRequest(
        std::nullopt,
        [this](const QJsonObject &account) {
            this->dankChatLoading_ = false;
            this->applyDankChatAccount(account);
            this->setStatus({});
            this->rebuildContent();
        },
        [this](const QString &error) {
            this->dankChatLoading_ = false;
            this->dankChatLoaded_ = false;
            this->setStatus(error, true);
            this->rebuildContent();
        });
}

void TwitchBadgePickerDialog::rebuildDankChat()
{
    const bool connected = !this->dankChatCookie_.isEmpty();

    // Title, hint and the connect button, like for BTTV.
    auto *headerRow = new QWidget(this->contentWidget_);
    auto *header = new QHBoxLayout(headerRow);
    header->setContentsMargins(0, 0, 0, 0);
    auto *texts = new QVBoxLayout();
    texts->setSpacing(0);
    auto *title = new QLabel("DankChat badge", this->contentWidget_);
    title->setObjectName("TwitchBadgePickerSectionLabel");
    texts->addWidget(title);
    auto *hint = new QLabel(
        connected ? "Choose the badge everyone sees. Automatic shows your "
                    "first one."
                  : "Connect DankChat to choose your badge.",
        this->contentWidget_);
    hint->setWordWrap(true);
    texts->addWidget(hint);
    header->addLayout(texts, 1);
    auto *connectButton =
        new QPushButton(connected ? "Disconnect" : "Connect", headerRow);
    connectButton->setCursor(Qt::PointingHandCursor);
    connectButton->setEnabled(!this->dankChatLoading_ &&
                              !this->actionInFlight_);
    QObject::connect(connectButton, &QPushButton::clicked, this,
                     [this, connected] {
                         // Later: both rebuild the content, which deletes this
                         // button.
                         QTimer::singleShot(0, this, [this, connected] {
                             if (connected)
                             {
                                 this->disconnectDankChat();
                             }
                             else
                             {
                                 this->connectDankChat();
                             }
                         });
                     });
    header->addWidget(connectButton, 0, Qt::AlignTop);
    this->contentLayout_->addWidget(headerRow);

    if (!connected || this->dankChatLoading_ || !this->dankChatLoaded_)
    {
        return;
    }
    if (this->dankChatBadges_.isEmpty())
    {
        this->contentLayout_->addWidget(
            makeEmptyListLabel(QStringLiteral("You have no DankChat badges."),
                               this->contentWidget_));
        return;
    }

    auto *gridWidget = new QWidget(this->contentWidget_);
    auto *grid = new QGridLayout(gridWidget);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(BADGE_GRID_SPACING);
    const int columns = this->badgeGridColumns();
    int index = 0;
    const auto place = [&](QWidget *tile) {
        grid->addWidget(tile, index / columns, index % columns);
        ++index;
    };
    const auto tileOf = [&](const DankChatBadgeOption &badge,
                            const QString &tooltip) {
        GqlBadge tileBadge;
        tileBadge.id = badge.id;
        tileBadge.setID = badge.id;
        tileBadge.title = tooltip;
        tileBadge.image1x = badge.url;
        tileBadge.image2x = badge.url;
        tileBadge.image4x = badge.url;
        return new BadgeTileButton(tileBadge, gridWidget);
    };

    // Wearing no badge
    auto *noneTile = new NoBadgeTileButton(gridWidget);
    noneTile->setToolTip(QStringLiteral("No DankChat badge"));
    noneTile->setSelected(this->dankChatChoice_ == u"hidden");
    noneTile->setEnabled(!this->actionInFlight_);
    if (this->dankChatChoice_ != u"hidden")
    {
        QObject::connect(noneTile, &QPushButton::clicked, this, [this] {
            this->selectDankChat(QJsonObject{{"type", "hidden"}},
                                 QStringLiteral("No DankChat badge"));
        });
    }
    place(noneTile);

    // The site's "Automatic": the first badge, chosen by DankChat
    auto *automaticTile = tileOf(this->dankChatBadges_.front(),
                                 QStringLiteral("Automatic (%1)")
                                     .arg(this->dankChatBadges_.front().title));
    automaticTile->setSelected(this->dankChatChoice_ == u"automatic");
    automaticTile->setEnabled(!this->actionInFlight_);
    if (this->dankChatChoice_ != u"automatic")
    {
        QObject::connect(automaticTile, &QPushButton::clicked, this, [this] {
            this->selectDankChat(QJsonObject{{"type", "automatic"}},
                                 QStringLiteral("Automatic"));
        });
    }
    place(automaticTile);

    for (const auto &badge : std::as_const(this->dankChatBadges_))
    {
        const auto key = QStringLiteral("badge:") + badge.id;
        auto *tile = tileOf(badge, badge.title);
        tile->setSelected(this->dankChatChoice_ == key);
        tile->setEnabled(!this->actionInFlight_);
        if (this->dankChatChoice_ != key)
        {
            QObject::connect(tile, &QPushButton::clicked, this,
                             [this, id = badge.id, name = badge.title] {
                                 this->selectDankChat(
                                     QJsonObject{{"type", "badge"}, {"id", id}},
                                     name);
                             });
        }
        place(tile);
    }
    this->contentLayout_->addWidget(gridWidget);
}

void TwitchBadgePickerDialog::connectDankChat()
{
    const QPointer<TwitchBadgePickerDialog> self = this;
    const auto cookie = this->askForToken(
        QStringLiteral("DankChat"), {}, QString::fromLatin1(DANKCHAT_SITE_URL),
        QStringLiteral(
            "1. Click \"Open DankChat\" and sign in there with Twitch.\n"
            "2. Open the developer tools (F12) and go to Application, then "
            "Cookies, then https://dank.chat.\n"
            "3. Copy the value of q_session and paste it below.\n\n"
            "It stays on this device. DankChat signs you out after about 30 "
            "days; then connect it again."),
        QStringLiteral("Value of q_session"));
    if (!self || !cookie)
    {
        return;
    }

    auto value = *cookie;
    // pasted together with its name
    if (value.startsWith(QStringLiteral("q_session=")))
    {
        value = value.mid(QStringLiteral("q_session=").size());
    }
    this->dankChatCookie_ = value;
    this->dankChatCookieRead_ = true;
    Credentials::instance().set(
        QString::fromLatin1(DANKCHAT_CREDENTIAL_PROVIDER),
        getApp()->getAccounts()->twitch.getCurrent()->getUserId(), value);
    this->setStatus({});
    this->loadDankChat(true);
}

void TwitchBadgePickerDialog::disconnectDankChat()
{
    Credentials::instance().erase(
        QString::fromLatin1(DANKCHAT_CREDENTIAL_PROVIDER),
        getApp()->getAccounts()->twitch.getCurrent()->getUserId());
    this->dankChatCookie_.clear();
    this->dankChatLoaded_ = false;
    this->dankChatBadges_.clear();
    this->dankChatChoice_.clear();
    this->setStatus({});
    this->rebuildContent();
}

void TwitchBadgePickerDialog::selectDankChat(const QJsonObject &choice,
                                             const QString &title)
{
    if (this->actionInFlight_)
    {
        return;
    }
    this->actionInFlight_ = true;
    this->setStatus({});
    this->rebuildContent();

    const QPointer<TwitchBadgePickerDialog> self = this;
    this->dankChatRequest(
        choice,
        [self, title](const QJsonObject &account) {
            if (!self)
            {
                return;
            }
            self->actionInFlight_ = false;
            self->applyDankChatAccount(account);
            self->channel_->addSystemMessage(
                QStringLiteral("DankChat badge set to: %1").arg(title));
            // the chat shows the new badge once DankChat's list has it
            if (auto *badges = getApp()->getDankChatBadges())
            {
                badges->load(
                    [userId = account.value("twitchId").toString()](bool ok) {
                        if (ok)
                        {
                            WindowManager::notifyBadgesUpdated(userId);
                        }
                    });
            }
            self->rebuildContent();
        },
        [self](const QString &error) {
            if (!self)
            {
                return;
            }
            self->actionInFlight_ = false;
            self->setStatus(
                QStringLiteral("Could not change the DankChat badge: %1")
                    .arg(error),
                true);
            self->rebuildContent();
        });
}

void TwitchBadgePickerDialog::bttvRequest(
    const QString &path, const std::optional<QJsonObject> &patch,
    const std::function<void(const QJsonObject &)> &onData,
    const std::function<void(const QString &)> &onError)
{
    const QPointer<TwitchBadgePickerDialog> self = this;
    auto request =
        NetworkRequest(
            QUrl(QString::fromLatin1(BTTV_API_URL) + path),
            patch ? NetworkRequestType::Patch : NetworkRequestType::Get)
            .header("Authorization", "Bearer " + this->bttvToken_.toUtf8())
            .header("Accept", "application/json")
            .timeout(15000);
    if (patch)
    {
        request = std::move(request).json(*patch);
    }
    std::move(request)
        .onSuccess([self, onData](const NetworkResult &result) {
            if (self)
            {
                onData(result.parseJson());
            }
        })
        .onError([self, onError](const NetworkResult &result) {
            if (!self)
            {
                return;
            }
            if (result.status() == 401)
            {
                onError(QStringLiteral(
                    "Your BetterTTV connection expired. Connect it again."));
                return;
            }
            const auto message = result.parseJson().value("message").toString();
            onError(message.isEmpty() ? result.formatError() : message);
        })
        .execute();
}

void TwitchBadgePickerDialog::loadBttv(bool force)
{
    BttvUsernameEffects::instance().refresh();

    if (this->bttvLoading_ || (this->bttvLoaded_ && !force))
    {
        return;
    }

    const auto twitchUserId =
        getApp()->getAccounts()->twitch.getCurrent()->getUserId();

    // The token is read from the credential store once.
    if (!this->bttvTokenRead_)
    {
        this->bttvLoading_ = true;
        this->setStatus("Loading BetterTTV...");
        this->rebuildContent();
        Credentials::instance().get(
            QString::fromLatin1(BTTV_CREDENTIAL_PROVIDER), twitchUserId, this,
            [this](const QString &token) {
                this->bttvTokenRead_ = true;
                this->bttvToken_ = token;
                this->bttvLoading_ = false;
                this->setStatus({});
                this->loadBttv(true);
            });
        return;
    }

    if (this->bttvToken_.isEmpty())
    {
        this->rebuildContent();
        return;
    }

    this->bttvLoading_ = true;
    this->setStatus("Loading BetterTTV badges...");
    this->rebuildContent();

    const QPointer<TwitchBadgePickerDialog> self = this;
    const auto fail = [self](const QString &error) {
        self->bttvLoading_ = false;
        self->setStatus(error, true);
        self->rebuildContent();
    };
    this->bttvRequest(
        QStringLiteral("account"), std::nullopt,
        [self, twitchUserId, fail](const QJsonObject &account) {
            // Only use a BetterTTV account that belongs to the current
            // Twitch account.
            const auto providerId = account.value("providerId").toString();
            if (!providerId.isEmpty() && providerId != twitchUserId)
            {
                fail(QStringLiteral("This BetterTTV connection belongs to a "
                                    "different Twitch account."));
                return;
            }
            self->bttvBadgeShown_ = account.value("subscriptionBadge").toBool();
            self->bttvBadgeId_ =
                account.value("subscriptionBadgeId").toString();
            self->bttvEffect_ = account.value("usernameEffect").toString();
            BttvUsernameEffects::instance().setUserEffect(
                getApp()->getAccounts()->twitch.getCurrent()->getUserName(),
                self->bttvEffect_);

            self->bttvRequest(
                QString::fromLatin1(BTTV_BADGE_PATH) +
                    QStringLiteral("/eligibility"),
                std::nullopt,
                [self, fail](const QJsonObject &eligibility) {
                    // They come with the latest one first.
                    self->bttvBadges_.clear();
                    const auto list =
                        eligibility.value("eligibleBadges").toArray();
                    for (const auto &value : list)
                    {
                        const auto badge = value.toObject();
                        const auto id = badge.value("badgeId").toString();
                        const auto url = badge.value("badgeUrl").toString();
                        if (id.isEmpty() || url.isEmpty())
                        {
                            continue;
                        }
                        GqlBadge tileBadge;
                        tileBadge.id = id;
                        tileBadge.setID = id;
                        tileBadge.image1x = url;
                        tileBadge.image2x = url;
                        tileBadge.image4x = url;
                        self->bttvBadges_.push_front(tileBadge);
                    }
                    for (qsizetype i = 0; i < self->bttvBadges_.size(); ++i)
                    {
                        self->bttvBadges_[i].title =
                            QStringLiteral("BetterTTV Pro badge %1").arg(i + 1);
                    }

                    const auto next = eligibility.value("nextBadgeUnlocksAt");
                    self->bttvNextUnlock_ =
                        next.isDouble()
                            ? QDateTime::fromMSecsSinceEpoch(
                                  static_cast<qint64>(next.toDouble()))
                            : QDateTime::fromString(next.toString(),
                                                    Qt::ISODateWithMs);

                    self->bttvRequest(
                        QString::fromLatin1(BTTV_EFFECT_PATH) +
                            QStringLiteral("/eligibility"),
                        std::nullopt,
                        [self](const QJsonObject &effects) {
                            self->bttvEffectEligibility_ = effects;
                            self->bttvLoading_ = false;
                            self->bttvLoaded_ = true;
                            self->setStatus({});
                            self->rebuildContent();
                        },
                        fail);
                },
                fail);
        },
        fail);
}

void TwitchBadgePickerDialog::rebuildBttv()
{
    const bool effects = this->view_ == View::BttvEffects;
    const bool connected = !this->bttvToken_.isEmpty();

    // Title, hint and the connect button, like for 7TV.
    auto *headerRow = new QWidget(this->contentWidget_);
    auto *header = new QHBoxLayout(headerRow);
    header->setContentsMargins(0, 0, 0, 0);
    auto *texts = new QVBoxLayout();
    texts->setSpacing(0);
    auto *title = new QLabel(
        effects ? "BetterTTV username effect" : "BetterTTV Pro badge",
        this->contentWidget_);
    title->setObjectName("TwitchBadgePickerSectionLabel");
    texts->addWidget(title);
    QString hintText;
    if (connected)
    {
        hintText = effects ? "Choose how BetterTTV users see your name."
                           : "Choose one of your BetterTTV Pro badges.";
    }
    else
    {
        hintText = effects ? "Connect BetterTTV to choose an effect."
                           : "Connect BetterTTV to choose a badge.";
    }
    auto *hint = new QLabel(hintText, this->contentWidget_);
    hint->setWordWrap(true);
    texts->addWidget(hint);
    header->addLayout(texts, 1);
    auto *connectButton =
        new QPushButton(connected ? "Disconnect" : "Connect", headerRow);
    connectButton->setCursor(Qt::PointingHandCursor);
    connectButton->setEnabled(!this->bttvLoading_ && !this->actionInFlight_);
    QObject::connect(connectButton, &QPushButton::clicked, this,
                     [this, connected] {
                         // Later: both rebuild the content, which deletes this
                         // button.
                         QTimer::singleShot(0, this, [this, connected] {
                             if (connected)
                             {
                                 this->disconnectBttv();
                             }
                             else
                             {
                                 this->connectBttv();
                             }
                         });
                     });
    header->addWidget(connectButton, 0, Qt::AlignTop);
    this->contentLayout_->addWidget(headerRow);

    if (!connected || this->bttvLoading_ || !this->bttvLoaded_)
    {
        return;
    }

    if (effects)
    {
        // Your name with each effect, two per row.
        auto user = getApp()->getAccounts()->twitch.getCurrent();
        const auto userName = user->getUserName();
        auto userColor = user->color();
        if (!userColor.isValid())
        {
            userColor = this->theme->window.text;
        }

        const auto needle = this->searchQuery_.trimmed();
        auto *list = new QWidget(this->contentWidget_);
        auto *effectGrid = new QGridLayout(list);
        effectGrid->setContentsMargins(0, 0, 0, 0);
        effectGrid->setSpacing(BADGE_GRID_SPACING);
        constexpr int effectColumns = 2;
        int effectIndex = 0;
        const auto addEffect = [&](const BttvUsernameEffect *effect) {
            const auto id = effect == nullptr ? QString{} : effect->id;
            auto *tile =
                new BttvEffectTileButton(effect, userName, userColor, list);
            tile->setSelected(id == this->bttvEffect_);
            if (effect == nullptr ||
                this->bttvEffectEligibility_.value(id).toBool())
            {
                tile->setEnabled(!this->actionInFlight_);
                QObject::connect(tile, &QPushButton::clicked, this, [this, id] {
                    this->selectBttvEffect(id);
                });
            }
            else
            {
                // Not unlocked: shown dimmed, with what unlocks it.
                tile->setEnabled(false);
                tile->setToolTip(effect->requirement.isEmpty()
                                     ? QStringLiteral("Locked")
                                     : effect->requirement);
                tile->setLocked(true);
            }
            effectGrid->addWidget(tile, effectIndex / effectColumns,
                                  effectIndex % effectColumns);
            ++effectIndex;
        };
        if (needle.isEmpty())
        {
            addEffect(nullptr);
        }
        // What BetterTTV lists for the account and the page doesn't
        // describe comes last, plain.
        auto catalog = BttvUsernameEffects::instance().effects();
        for (auto it = this->bttvEffectEligibility_.constBegin();
             it != this->bttvEffectEligibility_.constEnd(); ++it)
        {
            const auto id = it.key();
            if (it.value().isBool() &&
                std::ranges::find(catalog, id, &BttvUsernameEffect::id) ==
                    catalog.end())
            {
                catalog.push_back({
                    .id = id,
                    .label = BttvUsernameEffects::labelFromId(id),
                    .requirement = {},
                    .texture = {},
                    .outline = {},
                });
            }
        }
        for (const auto &effect : std::as_const(catalog))
        {
            if (effect.label.contains(needle, Qt::CaseInsensitive))
            {
                addEffect(&effect);
            }
        }
        if (effectIndex == 0)
        {
            delete list;
            this->contentLayout_->addWidget(makeEmptyListLabel(
                QStringLiteral("No matching effects."), this->contentWidget_));
            return;
        }
        this->contentLayout_->addWidget(list);
        return;
    }

    if (this->bttvBadges_.isEmpty())
    {
        this->contentLayout_->addWidget(makeEmptyListLabel(
            QStringLiteral("This account has no BetterTTV Pro badges."),
            this->contentWidget_));
        return;
    }

    const auto latestId = this->bttvBadges_.constLast().id;
    const bool usesLatest =
        this->bttvBadgeShown_ && this->bttvBadgeId_.isEmpty();
    const auto scale = this->scale();
    auto *latestButton = new BadgePickerToggleSwitch(this->contentWidget_);
    latestButton->setChecked(usesLatest);
    latestButton->setEnabled(!this->actionInFlight_);
    latestButton->updateMetrics(scale);
    QObject::connect(latestButton, &QPushButton::clicked, this,
                     [this, latestId](bool checked) {
                         this->selectBttv(true, checked ? QString{} : latestId);
                     });
    this->contentLayout_->addWidget(
        makeSettingRow("Always use your latest badge", latestButton,
                       this->contentWidget_, scale));

    const int gridColumns = this->badgeGridColumns();
    auto *gridWidget = new QWidget(this->contentWidget_);
    auto *grid = new QGridLayout(gridWidget);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(BADGE_GRID_SPACING);

    auto *noBadgeTile = new NoBadgeTileButton(gridWidget);
    noBadgeTile->setToolTip("No BetterTTV badge");
    noBadgeTile->setEnabled(!this->actionInFlight_);
    noBadgeTile->setSelected(!this->bttvBadgeShown_);
    QObject::connect(noBadgeTile, &QPushButton::clicked, this, [this] {
        this->selectBttv(false, {});
    });
    grid->addWidget(noBadgeTile, 0, 0);

    const auto shownId = usesLatest ? latestId : this->bttvBadgeId_;
    int index = 1;
    for (const auto &badge : std::as_const(this->bttvBadges_))
    {
        auto *tile = new BadgeTileButton(badge, gridWidget);
        tile->setEnabled(!this->actionInFlight_);
        tile->setSelected(this->bttvBadgeShown_ && badge.id == shownId);
        QObject::connect(tile, &QPushButton::clicked, this,
                         [this, id = badge.id] {
                             this->selectBttv(true, id);
                         });
        grid->addWidget(tile, index / gridColumns, index % gridColumns);
        ++index;
    }
    this->contentLayout_->addWidget(gridWidget);

    if (this->bttvNextUnlock_.isValid())
    {
        this->contentLayout_->addWidget(makeEmptyListLabel(
            QStringLiteral("Next badge unlocks on %1.")
                .arg(QLocale().toString(
                    this->bttvNextUnlock_.toLocalTime().date(),
                    QLocale::ShortFormat)),
            this->contentWidget_));
    }
}

void TwitchBadgePickerDialog::connectBttv()
{
    const QPointer<TwitchBadgePickerDialog> self = this;
    const auto token = this->askForToken(
        QStringLiteral("BetterTTV"), QString::fromLatin1(BTTV_TOKEN_COMMAND),
        QStringLiteral("https://betterttv.com/dashboard/pro"));
    if (!self || !token)
    {
        return;
    }

    this->bttvToken_ = *token;
    this->bttvTokenRead_ = true;
    Credentials::instance().set(
        QString::fromLatin1(BTTV_CREDENTIAL_PROVIDER),
        getApp()->getAccounts()->twitch.getCurrent()->getUserId(), *token);
    this->setStatus({});
    this->loadBttv(true);
}

void TwitchBadgePickerDialog::disconnectBttv()
{
    Credentials::instance().erase(
        QString::fromLatin1(BTTV_CREDENTIAL_PROVIDER),
        getApp()->getAccounts()->twitch.getCurrent()->getUserId());
    this->bttvToken_.clear();
    this->bttvLoaded_ = false;
    this->bttvBadges_.clear();
    this->bttvEffect_.clear();
    this->bttvEffectEligibility_ = {};
    this->setStatus({});
    this->rebuildContent();
}

void TwitchBadgePickerDialog::selectBttvEffect(const QString &effect)
{
    if (this->actionInFlight_ || effect == this->bttvEffect_)
    {
        return;
    }

    const auto previous = this->bttvEffect_;
    this->bttvEffect_ = effect;
    this->actionInFlight_ = true;
    this->setStatus({});
    this->rebuildContent();

    auto label = BttvUsernameEffects::labelFromId(effect);
    const auto catalog = BttvUsernameEffects::instance().effects();
    for (const auto &known : catalog)
    {
        if (effect == known.id)
        {
            label = known.label;
        }
    }

    const QPointer<TwitchBadgePickerDialog> self = this;
    this->bttvRequest(
        QString::fromLatin1(BTTV_EFFECT_PATH),
        QJsonObject{{"effect", effect.isEmpty() ? QJsonValue(QJsonValue::Null)
                                                : QJsonValue(effect)}},
        [self, label, effect](const QJsonObject &) {
            self->actionInFlight_ = false;
            BttvUsernameEffects::instance().setUserEffect(
                getApp()->getAccounts()->twitch.getCurrent()->getUserName(),
                effect);
            self->channel_->addSystemMessage(
                label.isEmpty()
                    ? QStringLiteral("BetterTTV username effect removed.")
                    : QStringLiteral("BetterTTV username effect set to: %1")
                          .arg(label));
            self->rebuildContent();
        },
        [self, previous](const QString &error) {
            self->actionInFlight_ = false;
            self->bttvEffect_ = previous;
            self->setStatus(error, true);
            self->rebuildContent();
        });
}

void TwitchBadgePickerDialog::selectBttv(bool show, const QString &badgeId)
{
    if (this->actionInFlight_)
    {
        return;
    }

    const bool previousShown = this->bttvBadgeShown_;
    const auto previousId = this->bttvBadgeId_;
    const bool idChanges = show && badgeId != previousId;
    const bool shownChanges = show != previousShown;
    if (!idChanges && !shownChanges)
    {
        return;
    }

    this->bttvBadgeShown_ = show;
    if (show)
    {
        this->bttvBadgeId_ = badgeId;
    }
    this->actionInFlight_ = true;
    this->setStatus({});
    this->rebuildContent();

    const QPointer<TwitchBadgePickerDialog> self = this;
    const auto path = QString::fromLatin1(BTTV_BADGE_PATH);
    const std::function<void()> done = [self, show, badgeId] {
        self->actionInFlight_ = false;
        QString message;
        if (!show)
        {
            message = QStringLiteral("BetterTTV badge cleared.");
        }
        else if (badgeId.isEmpty())
        {
            message =
                QStringLiteral("BetterTTV badge set to: always the latest");
        }
        else
        {
            QString title;
            for (const auto &badge : std::as_const(self->bttvBadges_))
            {
                if (badge.id == badgeId)
                {
                    title = badge.title;
                }
            }
            message = QStringLiteral("BetterTTV badge set to: %1").arg(title);
        }
        self->channel_->addSystemMessage(message);
        self->rebuildContent();
    };
    const std::function<void(const QString &)> fail =
        [self, previousShown, previousId](const QString &error) {
            self->actionInFlight_ = false;
            self->bttvBadgeShown_ = previousShown;
            self->bttvBadgeId_ = previousId;
            self->setStatus(error, true);
            self->rebuildContent();
        };
    // Which badge and whether it's shown are set one after the other.
    const std::function<void()> setShown = [self, path, show, done, fail] {
        self->bttvRequest(
            path, QJsonObject{{"badge", show}},
            [done](const QJsonObject &) {
                done();
            },
            fail);
    };

    if (!idChanges)
    {
        setShown();
        return;
    }
    this->bttvRequest(
        path,
        QJsonObject{{"badgeId", badgeId.isEmpty() ? QJsonValue(QJsonValue::Null)
                                                  : QJsonValue(badgeId)}},
        [shownChanges, setShown, done](const QJsonObject &) {
            if (shownChanges)
            {
                setShown();
            }
            else
            {
                done();
            }
        },
        fail);
}

QString TwitchBadgePickerDialog::authTokenOrMessage()
{
    QString authError;
    const auto auth = MoltorinoAuth::resolveCurrentUserToken(&authError);
    if (auth.hasToken())
        return auth.token;

    const auto message =
        authError.isEmpty()
            ? MoltorinoAuth::authRequiredMessage("using badge picker")
            : authError;
    this->setStatus(message, true);
    return {};
}

}  // namespace chatterino
