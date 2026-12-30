// SPDX-FileCopyrightText: 2025 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#pragma once

#include "messages/Message.hpp"
#include "providers/moltorino/MoltorinoFeatureFlags.hpp"
#include "providers/twitch/api/TwitchGql.hpp"
#include "widgets/DraggablePopup.hpp"

#include <QDateTime>
#include <QJsonObject>
#include <QMap>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <QVector>

#include <functional>
#include <optional>

class QLabel;
class QLineEdit;
class QPushButton;
class QScrollArea;
class QResizeEvent;
class QShowEvent;
class QSizeGrip;
class QMouseEvent;
class QVBoxLayout;

namespace chatterino {

class MessageView;
class Image;
using ImagePtr = std::shared_ptr<Image>;
class SvgButton;
class Button;
class TwitchChannel;

struct EventBadge {
    QString id;
    QString name;
    QString imageUrl;
    QString streamDatabaseUrl;
    QDateTime startAt;
    QDateTime endAt;
    std::optional<bool> free;
};

class TwitchBadgePickerDialog : public DraggablePopup
{
public:
    TwitchBadgePickerDialog(TwitchChannel *channel, QWidget *parent = nullptr);

    static void showDialog(TwitchChannel *channel, QWidget *parent = nullptr);

protected:
    void themeChangedEvent() override;
    void scaleChangedEvent(float scale) override;
    void resizeEvent(QResizeEvent *event) override;
    void showEvent(QShowEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    enum class View {
        GlobalBadges,
        ChannelBadges,
        EventBadges,
        Color,
        /// The order of the user's own badges
        Order,
        Bttv,
        BttvEffects,
        Moltorino,
        Solrino,
        Satorino,
        Moddex,
        Betterino,
        CyexTv,
        CyexPaint,
        CyexDeck,
        TurtegBot,
        Thisge,
        Wydios,
        Chatlee,
        JilChat,
        Bluzyrino,
        DankChat,
        BadgeHQ,
        SevenOverlay,
        SevenTvBadges,
        SevenTvPaints,
        JiltvPaints,
        JiltvBadges,
        JiltvFrames,
        JiltvFonts,
    };

    struct SevenTvPaint {
        QString id;
        QString name;
    };

    /// A Moltorino supporter badge and whether the user owns it.
    struct MoltorinoBadgeOption {
        GqlBadge badge;
        bool owned = false;
    };

    void loadBadges(bool force = false);
    void loadEventBadges(bool force = false);
    void switchView(View view);
    void rebuildContent();
    void rebuildGlobalBadges();
    void rebuildChannelBadges();
    void rebuildEventBadges();
    void rebuildColors();
    void rebuildOrder();
    void loadMoltorinoBadges(bool force = false);
    void rebuildMoltorinoBadges();
    void selectMoltorino(const QString &badgeId);
    void loadSolrinoBadges(bool force = false);
    void rebuildSolrinoBadges();
    /// Makes the Solrino badge `badgeId` the one worn; none if empty.
    void selectSolrino(const QString &badgeId);
    /// Satorino: signed in with the __Host-satorino session cookie of
    /// satorino.satos.cc
    void loadSatorino(bool force = false);
    void rebuildSatorino();
    void connectSatorino();
    void disconnectSatorino();
    /// Equips/unequips the Satorino badge `artworkId`, or hides all if empty.
    void selectSatorino(const QString &artworkId);
    void satorinoRequest(
        const std::optional<QJsonObject> &post,
        const std::function<void(const QJsonObject &)> &onData,
        const std::function<void(const QString &)> &onError);
    void loadModdex(bool force = false);
    void rebuildModdex();
    void connectModdex();
    void disconnectModdex();
    void selectModdex(const QString &slug, const QString &name);
    void setModdexAnimate(bool on);
    void moddexServerAction(
        const QString &actionId, const QString &argJson, bool isAnimateAction,
        bool allowRediscover,
        const std::function<void(const QJsonObject &result)> &onSuccess,
        const std::function<void(const QString &error)> &onError);
    void discoverModdexActionIds(const std::function<void(bool ok)> &onDone);
    void loadBetterino(bool force = false, bool preserveStatus = false);
    void rebuildBetterino();
    void applyBetterinoSelected(const QJsonObject &selectedObj);
    void applyBetterinoUserData(const QJsonObject &data,
                                const QString &twitchUserId,
                                bool preserveStatus);
    void fetchBetterinoPublicUser(const QString &twitchUserId,
                                  bool preserveStatus);
    void connectBetterino();
    void disconnectBetterino();
    void fetchBetterinoCsrf(
        const QString &phpSessionId,
        const std::function<void(const QString &csrf)> &onSuccess,
        const std::function<void(const QString &error)> &onError);
    void selectBetterino(const QJsonObject &body, const QString &doneMessage,
                         bool requiresPlan = false, bool allowRetry = true);
    void cyexRequest(
        const QString &query, const QJsonObject &variables,
        const std::function<void(const QJsonObject &data)> &onData,
        const std::function<void(const QString &error)> &onError);
    void cyexRequestWithToken(
        const QString &token, bool useCookie, bool allowAuthFallback,
        const QString &query, const QJsonObject &variables,
        const std::function<void(const QJsonObject &data, bool usedCookie)>
            &onData,
        const std::function<void(const QString &error)> &onError);
    void ensureCyexTokenLoaded(const std::function<void()> &onReady);
    void connectCyex();
    void disconnectCyex();
    void loadCyexTv(bool force = false);
    void rebuildCyexTv();
    void selectCyexTv(const QString &badgeId, const QString &title,
                      const QJsonObject &rawBadge);
    void rebuildCyexPaint();
    void selectCyexPaint(const QString &paintId, const QString &name,
                         const QJsonObject &rawPaint);
    void loadCyexDeck(bool force = false);
    void rebuildCyexDeck();
    void applyCyexDeckData(const QJsonObject &deckObj,
                           const QString &twitchUserId);
    void selectCyexDeck(const QString &badgeId, const QString &title);
    void turtegRequest(
        const QString &path, const std::optional<QJsonObject> &putBody,
        const std::function<void(const QJsonObject &data)> &onData,
        const std::function<void(const QString &error)> &onError);
    void connectTurtegBot();
    void disconnectTurtegBot();
    void loadTurtegBot(bool force = false);
    void rebuildTurtegBot();
    void selectTurtegBot(const QString &badgeId, const QString &title,
                         const QJsonObject &rawBadge);
    void thisgeRequest(
        const QString &path, const std::optional<QJsonObject> &postBody,
        const std::function<void(const QJsonObject &data)> &onData,
        const std::function<void(const QString &error)> &onError);
    void thisgeRequestWithCookie(
        const QString &cookie, const QString &path,
        const std::optional<QJsonObject> &postBody,
        const std::function<void(const QJsonObject &data)> &onData,
        const std::function<void(const QString &error)> &onError);
    void connectThisge();
    void disconnectThisge();
    void loadThisge(bool force = false);
    void rebuildThisge();
    void selectThisge(const QString &badgeId, const QString &name,
                      const QString &imageUrl);
    void wydiosRequest(
        const QString &path, const std::optional<QJsonObject> &patchBody,
        const std::function<void(const QJsonObject &data)> &onData,
        const std::function<void(const QString &error)> &onError);
    void wydiosRequestWithToken(
        const QString &token, bool useCookie, bool allowAuthFallback,
        const QString &path, const std::optional<QJsonObject> &patchBody,
        const std::function<void(const QJsonObject &data, bool usedCookie)>
            &onData,
        const std::function<void(const QString &error)> &onError);
    void connectWydios();
    void disconnectWydios();
    void loadWydios(bool force = false);
    void rebuildWydios();
    void selectWydios(int badgeId, const QString &title,
                      const QJsonObject &rawBadge);
    void loadChatleeBadges(bool force = false);
    void rebuildChatleeBadges();
    /// Makes the Chatlee badge `slug` the one worn; none if empty.
    void selectChatlee(const QString &slug);
    void loadBadgeHQBadges(bool force = false);
    void rebuildBadgeHQBadges();
    /// A section of BadgeHQ badges to pick one of, or none
    void addBadgeHQSlot(const QString &title, const QString &noneTooltip,
                        const QVector<GqlBadge> &options,
                        const QString &selected,
                        const std::function<void(const QString &)> &select);
    /// Takes over the user as BadgeHQ describes it
    void applyBadgeHQUser(const QJsonObject &user);
    /// Sends one change of the user's BadgeHQ badges
    void putBadgeHQ(const QJsonObject &body, const QString &doneMessage);
    /// Makes the BadgeHQ badge `badgeId` the one worn; none if empty.
    void selectBadgeHQ(const QString &badgeId);
    /// The same for the staff slot of developers and contributors
    void selectBadgeHQStaff(const QString &badgeId);
    /// Whether the supporter badge `badgeId` moves (Mega Supporters)
    void setBadgeHQAnimated(const QString &badgeId, bool on);
    void loadSevenOverlayBadges(bool force = false);
    void rebuildSevenOverlayBadges();
    /// Makes the 7Overlay badge `badgeId` the one shown; none if empty.
    void selectSevenOverlay(const QString &badgeId);
    void loadJilChatBadges(bool force = false);
    void rebuildJilChatBadges();
    /// Makes the badge with `slug` the one shown in chat; none if empty.
    void selectJilChat(const QString &slug);
    void rebuildBluzyrinoBadges();
    /// Makes the donor badge `badgeId` the one shown in chat.
    void selectBluzyrino(const QString &badgeId, const QString &title);

    /// DankChat: signed in with the session cookie of dank.chat, which only
    /// its site hands out
    void loadDankChat(bool force);
    void rebuildDankChat();
    void connectDankChat();
    void disconnectDankChat();
    /// `choice` like the site sends it: automatic, hidden or a badge
    void selectDankChat(const QJsonObject &choice, const QString &title);
    void dankChatRequest(const std::optional<QJsonObject> &put,
                         const std::function<void(const QJsonObject &)> &onData,
                         const std::function<void(const QString &)> &onError);
    void applyDankChatAccount(const QJsonObject &account);
    void loadBttv(bool force = false);
    void rebuildBttv();
    void connectBttv();
    void disconnectBttv();
    /// Shows the BetterTTV Pro badge `badgeId` (the latest one if empty) or,
    /// with `show` off, none.
    void selectBttv(bool show, const QString &badgeId);
    /// Styles the user's name with the BetterTTV effect `effect`; with none
    /// if empty.
    void selectBttvEffect(const QString &effect);
    /// A request to BetterTTV as the connected user; a PATCH with `patch`.
    void bttvRequest(const QString &path,
                     const std::optional<QJsonObject> &patch,
                     const std::function<void(const QJsonObject &)> &onData,
                     const std::function<void(const QString &)> &onError);
    /// Asks for the token of the user's `service` account, which the
    /// `command` copies in the browser console on `site`.
    /// Without `command`, `steps` say how to get the token and the button
    /// only opens `site`.
    std::optional<QString> askForToken(const QString &service,
                                       const QString &command,
                                       const QString &site,
                                       const QString &steps = {},
                                       const QString &placeholder = {});
    void loadSevenTv(bool force = false);
    void rebuildSevenTv();
    void connectSevenTv();
    void disconnectSevenTv();
    void selectSevenTv(bool paint, const QString &id);
    void loadSevenTvPaintData();
    void loadJiltv(bool force = false);
    void rebuildJiltv();
    void signInJiltv();
    void signOutJiltv();
    void selectJiltv(View kind, const QString &id);
    /// The image of a JilTV frame, or nullptr for none
    ImagePtr jiltvFrameImage(const QString &id) const;
    /// The frame shown around the own profile picture in the preview
    ImagePtr previewFrame() const;
    void loadOwnAvatar();
    void sevenTvRequest(const QString &query, const QJsonObject &variables,
                        const std::function<void(const QJsonObject &)> &onData,
                        const std::function<void(const QString &)> &onError);
    void clearContent();
    void deselectGlobal();
    void deselectChannel();
    void setFlairHidden(bool hidden);
    void refreshStyle();
    void setStatus(const QString &text, bool error = false);
    void selectGlobal(const GqlBadge &badge);
    void selectChannel(const GqlBadge &badge);
    void selectRole(const GqlBadge &badge);
    void selectColor(const QString &color);
    QString authTokenOrMessage();
    void applySizeConstraints();
    [[nodiscard]] Qt::Edges resizeEdgesAt(const QPoint &pos) const;
    void updateResizeCursor(Qt::Edges edges);
    /// The dialog width the widest tab row needs to show its labels whole
    int tabRowsWidth() const;
    void updateSearchVisibility();
    void updatePreview();
    [[nodiscard]] MessagePtr buildPreviewMessage() const;
    void applyPreviewDialogWidth(int contentPixelWidth);
    /// How many tiles of `tileSize` fit next to each other; badge tiles
    /// without it.
    [[nodiscard]] int badgeGridColumns(int tileSize = 0) const;

    TwitchChannel *channel_{};

    QVBoxLayout *mainLayout_{};
    QWidget *headerWidget_{};
    QLabel *headerTitleLabel_{};
    QPushButton *globalTabButton_{};
    QPushButton *channelTabButton_{};
    QPushButton *eventTabButton_{};
    QPushButton *colorTabButton_{};
    QPushButton *orderTabButton_{};
    QPushButton *bttvTabButton_{};
    QPushButton *bttvEffectTabButton_{};
    QPushButton *moltorinoTabButton_{};
    QPushButton *solrinoTabButton_{};
    QPushButton *satorinoTabButton_{};
    QPushButton *moddexTabButton_{};
    QPushButton *betterinoTabButton_{};
    QPushButton *cyexTvTabButton_{};
    QPushButton *cyexPaintTabButton_{};
    QPushButton *cyexDeckTabButton_{};
    QPushButton *turtegBotTabButton_{};
    QPushButton *thisgeTabButton_{};
    QPushButton *wydiosTabButton_{};
    QPushButton *chatleeTabButton_{};
    QPushButton *jilChatTabButton_{};
    QPushButton *bluzyrinoTabButton_{};
    QPushButton *dankChatTabButton_{};
    QPushButton *badgeHQTabButton_{};
    QPushButton *sevenOverlayTabButton_{};
    QPushButton *sevenTvBadgeTabButton_{};
    QPushButton *sevenTvPaintTabButton_{};
    QPushButton *jiltvPaintTabButton_{};
    QPushButton *jiltvBadgeTabButton_{};
    QPushButton *jiltvFrameTabButton_{};
    QPushButton *jiltvFontTabButton_{};
    /// The rows of tab buttons (QHBoxLayouts)
    QVBoxLayout *tabRows_{};
    QWidget *searchRowWidget_{};
    QLineEdit *searchInput_{};
    Button *pinButton_{};
    SvgButton *closeButton_{};
    QScrollArea *scrollArea_{};
    QWidget *contentWidget_{};
    QVBoxLayout *contentLayout_{};
    QLabel *statusLabel_{};
    QWidget *previewWidget_{};
    MessageView *previewView_{};
    QWidget *previewAvatar_{};
    QSizeGrip *sizeGrip_{};
    bool userResized_ = false;
    bool restoringSize_ = false;
    Qt::Edges resizeEdges_{};
    QPoint resizeStartGlobal_;
    QRect resizeStartGeometry_;
    /// The own profile picture, for the preview and the frames
    ImagePtr ownAvatar_;

    View view_ = View::GlobalBadges;
    GqlChatSettingsBadges badges_;
    bool badgesLoaded_ = false;
    bool badgesLoading_ = false;
    bool actionInFlight_ = false;
    bool initialFetchDone_ = false;
    QString statusText_;
    bool statusIsError_ = false;
    QString searchQuery_;
    int lastBadgeGridColumns_ = -1;

    QVector<EventBadge> eventBadgesCache_;
    bool eventBadgesLoading_ = false;
    bool eventBadgesLoaded_ = false;
    QDateTime eventBadgesCacheTime_;

    QVector<MoltorinoBadgeOption> moltorinoBadges_;
    /// The profile from /v2/badges/me, sent back with a new selection.
    QJsonObject moltorinoProfile_;
    QString moltorinoSelected_;
    bool moltorinoLoading_ = false;
    bool moltorinoLoaded_ = false;

    /// The same for Solrino, whose server works like Moltorino's but takes
    /// the Twitch login
    QVector<MoltorinoBadgeOption> solrinoBadges_;
    QJsonObject solrinoProfile_;
    QString solrinoSelected_;
    bool solrinoLoading_ = false;
    bool solrinoLoaded_ = false;

    struct SatorinoBadgeOption {
        GqlBadge badge;
        bool cosmetic = false;
    };
    /// The value of the __Host-satorino cookie of satorino.satos.cc
    QString satorinoCookie_;
    bool satorinoCookieRead_ = false;
    bool satorinoLoading_ = false;
    bool satorinoLoaded_ = false;
    QJsonObject satorinoMe_;
    QJsonObject satorinoCatalogue_;
    QJsonObject satorinoCosmetics_;
    QVector<SatorinoBadgeOption> satorinoBadges_;
    /// Currently equipped artwork IDs in display order
    QStringList satorinoOrder_;
    /// Regular (non-cosmetic) equipped artwork IDs in selection-age order
    QStringList satorinoQueue_;
    int satorinoBadgeLimit_ = 1;

    struct ModdexBadgeOption {
        QString slug;
        QString name;
        bool design = false;
        GqlBadge badge;
    };
    QString moddexCookie_;
    bool moddexCookieRead_ = false;
    bool moddexLoading_ = false;
    bool moddexLoaded_ = false;
    bool moddexPatron_ = false;
    bool moddexAnimate_ = true;
    QString moddexSelected_;
    QString moddexSelectActionId_;
    QString moddexAnimateActionId_;
    QVector<ModdexBadgeOption> moddexBadges_;

    struct BetterinoTomoeOption {
        int level = 0;
        GqlBadge badge;
        QString spinUrl;
        bool t6Unlocked = false;
    };
    struct BetterinoOwnedBadge {
        int id = 0;
        QString name;
        int ownedTomoeLevel = 0;
        bool t6Unlocked = false;
        bool wearAlways = true;
        GqlBadge badge;
        QVector<BetterinoTomoeOption> tomoeLevels;
    };
    struct BetterinoSimpleItem {
        int id = 0;
        GqlBadge badge;
    };
    QString betterinoCredential_;
    bool betterinoCredentialRead_ = false;
    QString betterinoCsrf_;
    QString betterinoSiteUserId_;
    std::optional<bool> betterinoCanWearAll_;
    bool betterinoLoading_ = false;
    bool betterinoLoaded_ = false;
    bool betterinoNoAccount_ = false;
    QVector<BetterinoOwnedBadge> betterinoBadges_;
    QVector<BetterinoSimpleItem> betterinoCollectors_;
    QVector<BetterinoSimpleItem> betterinoFrames_;
    QString betterinoSelectedType_;
    int betterinoSelectedId_ = 0;
    int betterinoSelectedTomoe_ = 0;
    bool betterinoSelectedT6_ = false;
    int betterinoSelectedFrameId_ = 0;

    struct CyexTvBadgeOption {
        QString id;
        GqlBadge badge;
        bool locked = false;
        QJsonObject rawBadge;
    };
    struct CyexTvPaintOption {
        QString id;
        QString name;
        bool locked = false;
        QJsonObject rawPaint;
    };
    struct CyexDeckBadgeOption {
        QString id;
        GqlBadge badge;
        QJsonObject rawBadge;
    };
    struct TurtegBotBadgeOption {
        QString id;
        GqlBadge badge;
        QJsonObject rawBadge;
    };

    QString cyexToken_;
    bool cyexTokenRead_ = false;
    bool cyexTvLoading_ = false;
    bool cyexTvLoaded_ = false;
    QVector<CyexTvBadgeOption> cyexTvBadges_;
    QString cyexTvSelected_;
    QVector<CyexTvPaintOption> cyexTvPaints_;
    QString cyexTvPaintSelected_;
    bool cyexDeckLoading_ = false;
    bool cyexDeckLoaded_ = false;
    bool cyexDeckAvailable_ = true;
    QVector<CyexDeckBadgeOption> cyexDeckBadges_;
    QString cyexDeckSelected_;
    QJsonObject cyexDeckPlus_;

    QString turtegToken_;
    bool turtegTokenRead_ = false;
    QString turtegUserId_;
    bool turtegLoading_ = false;
    bool turtegLoaded_ = false;
    QVector<TurtegBotBadgeOption> turtegBadges_;
    QString turtegSelected_;

    struct ThisgeBadgeOption {
        QString id;
        QString name;
        QString imageUrl;
        GqlBadge badge;
    };
    QString thisgeCookie_;
    bool thisgeCookieRead_ = false;
    bool thisgeLoading_ = false;
    bool thisgeLoaded_ = false;
    QVector<ThisgeBadgeOption> thisgeBadges_;
    QString thisgeSelected_;

    struct WydiosBadgeOption {
        int id = 0;
        GqlBadge badge;
        QJsonObject rawBadge;
    };
    QString wydiosToken_;
    bool wydiosTokenRead_ = false;
    bool wydiosLoading_ = false;
    bool wydiosLoaded_ = false;
    QVector<WydiosBadgeOption> wydiosBadges_;
    int wydiosSelected_ = 0;

    /// The Chatlee badges the user owns. `badge.id` is the slug.
    QVector<MoltorinoBadgeOption> chatleeBadges_;
    QString chatleeSelected_;
    bool chatleeLoading_ = false;
    bool chatleeLoaded_ = false;
    /// The BadgeHQ badges the user owns, and the staff ones
    QVector<GqlBadge> badgeHQBadges_;
    QString badgeHQSelected_;
    QVector<GqlBadge> badgeHQStaff_;
    QString badgeHQStaffSelected_;
    /// Supporter badge id -> whether it moves (Mega Supporters only)
    QMap<QString, bool> badgeHQAnimated_;
    bool badgeHQLoading_ = false;
    bool badgeHQLoaded_ = false;
    /// The 7Overlay badges the user can show, and the one shown
    QVector<GqlBadge> sevenOverlayBadges_;
    QString sevenOverlaySelected_;
    bool sevenOverlayLoading_ = false;
    bool sevenOverlayLoaded_ = false;

    /// A JilChat badge and whether the user owns it. `badge.id` is its slug.
    struct JilChatBadgeOption {
        GqlBadge badge;
        /// Milestone badges are picked by their months instead, see the slug.
        QString badgeId;
        bool owned = false;
    };
    QVector<JilChatBadgeOption> jilChatBadges_;
    /// The slug of the badge shown in chat; empty for none.
    QString jilChatSelected_;
    bool jilChatLoading_ = false;
    bool jilChatLoaded_ = false;

    /// The Bluzyrino donor badge just picked, until the registry lists it.
    QString bluzyrinoPending_;

    struct DankChatBadgeOption {
        QString id;
        QString title;
        QString url;
    };
    /// The value of the q_session cookie of dank.chat
    QString dankChatCookie_;
    bool dankChatCookieRead_ = false;
    bool dankChatLoading_ = false;
    bool dankChatLoaded_ = false;
    QVector<DankChatBadgeOption> dankChatBadges_;
    /// "automatic", "hidden" or "badge:<id>", like the site
    QString dankChatChoice_;

    /// The user's BetterTTV token, kept in the system credential store.
    QString bttvToken_;
    bool bttvTokenRead_ = false;
    /// The unlocked Pro badges, the latest one last.
    QVector<GqlBadge> bttvBadges_;
    bool bttvBadgeShown_ = false;
    /// The Pro badge picked; empty for always the latest one.
    QString bttvBadgeId_;
    QDateTime bttvNextUnlock_;
    /// The username effect in use; empty for none.
    QString bttvEffect_;
    /// The username effects by their id, true for the unlocked ones.
    QJsonObject bttvEffectEligibility_;
    bool bttvLoading_ = false;
    bool bttvLoaded_ = false;

    /// The user's 7TV token, kept in the system credential store.
    QString sevenTvToken_;
    bool sevenTvTokenRead_ = false;
    QString sevenTvUserId_;
    QVector<GqlBadge> sevenTvBadges_;
    QVector<SevenTvPaint> sevenTvPaints_;
    QString sevenTvActiveBadge_;
    QString sevenTvActivePaint_;
    bool sevenTvLoading_ = false;
    bool sevenTvLoaded_ = false;

    /// What the user owns on JilTV (signed in with JilTV, see JiltvAuth).
    /// Frames are the avatar decorations; fonts are name fonts (id, name).
    QVector<SevenTvPaint> jiltvPaints_;
    QVector<GqlBadge> jiltvBadges_;
    QVector<GqlBadge> jiltvFrames_;
    QVector<SevenTvPaint> jiltvFonts_;
    QString jiltvActivePaint_;
    QString jiltvActiveBadge_;
    QString jiltvActiveFrame_;
    QString jiltvActiveFont_;
    bool jiltvLoading_ = false;
    bool jiltvLoaded_ = false;

    static std::vector<QPointer<TwitchBadgePickerDialog>> activeDialogs_;
};

}  // namespace chatterino
