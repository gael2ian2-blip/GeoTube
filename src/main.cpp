#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/ProfilePage.hpp>
#include <Geode/utils/web.hpp>
#include <Geode/ui/BasedButtonSprite.hpp>
#include <Geode/ui/Popup.hpp>
#include <matjson.hpp>

using namespace geode::prelude;

static const std::string kVideosUrl = "https://raw.githubusercontent.com/gael2ian2-blip/GeoTube/main/videos.json";
static const std::string kSubmitFormUrl = "https://github.com/gael2ian2-blip/GeoTube/issues/new";

struct GeoChannel {
    std::string author;
    std::string ytHandle;
    std::string gdAccount;
    int gdAccountID = 0;
    std::string avatarUrl;
    std::string bannerUrl;
};

struct GeoVideoItem {
    std::string id;
    std::string title;
    std::string author;
    std::string gdAccount;
    int gdAccountID = 0;
    std::string category; // "video", "showcase", "news"
    std::string lang;     // "es", "en"
    std::string source;   // "community", "official"
    int hype = 0;
};

static std::string cleanForBMFont(std::string const& input) {
    std::string out;
    out.reserve(input.size());
    for (unsigned char c : input) {
        if (c >= 32 && c <= 126) {
            out.push_back(static_cast<char>(c));
        }
    }
    return out;
}

class GeoTubeManager {
public:
    static GeoTubeManager& get() {
        static GeoTubeManager instance;
        return instance;
    }

    std::vector<GeoVideoItem> items;
    std::map<int, GeoChannel> channels;
    std::map<std::string, CCTexture2D*> thumbCache;
    bool isLoaded = false;

    bool parseJson(std::string const& raw) {
        auto parsed = matjson::parse(raw);
        if (!parsed.isOk()) return false;
        auto root = parsed.unwrap();

        items.clear();
        channels.clear();

        if (root.contains("channels") && root["channels"].isObject()) {
            for (auto const& [key, val] : root["channels"]) {
                GeoChannel ch;
                ch.author = val["author"].asString().unwrapOr("Creador GD");
                ch.ytHandle = val["ytHandle"].asString().unwrapOr("");
                ch.gdAccount = val["gdAccount"].asString().unwrapOr(ch.author);
                ch.gdAccountID = static_cast<int>(val["gdAccountID"].asInt().unwrapOr(0));
                ch.avatarUrl = val["avatar"].asString().unwrapOr("");
                ch.bannerUrl = val["banner"].asString().unwrapOr("");
                if (ch.gdAccountID > 0) {
                    channels[ch.gdAccountID] = ch;
                }
            }
        }

        if (root.contains("items") && root["items"].isArray()) {
            auto arrRes = root["items"].asArray();
            if (arrRes.isOk()) {
                for (auto const& el : arrRes.unwrap()) {
                    GeoVideoItem item;
                    item.id = el["id"].asString().unwrapOr("");
                    if (item.id.empty()) continue;

                    item.title = el["title"].asString().unwrapOr("Video de Geometry Dash");
                    item.gdAccountID = static_cast<int>(el["gdAccountID"].asInt().unwrapOr(0));
                    item.author = el["author"].asString().unwrapOr("");
                    item.gdAccount = el["gdAccount"].asString().unwrapOr("");

                    if (item.gdAccountID > 0 && channels.count(item.gdAccountID)) {
                        auto const& ch = channels[item.gdAccountID];
                        if (item.author.empty()) item.author = ch.author;
                        if (item.gdAccount.empty()) item.gdAccount = ch.gdAccount;
                    }
                    if (item.author.empty()) item.author = "Comunidad GD";

                    item.category = el["category"].asString().unwrapOr("video");
                    item.lang = el["lang"].asString().unwrapOr("es");
                    item.source = el["source"].asString().unwrapOr("community");
                    item.hype = static_cast<int>(el["hype"].asInt().unwrapOr(0));

                    items.push_back(item);
                }
            }
        }

        std::stable_sort(items.begin(), items.end(), [](GeoVideoItem const& a, GeoVideoItem const& b) {
            bool aComm = (a.source == "community");
            bool bComm = (b.source == "community");
            return aComm && !bComm;
        });

        isLoaded = true;
        return true;
    }

    bool isSubscribed(int accountID) {
        if (accountID <= 0) return false;
        return Mod::get()->getSavedValue<bool>(fmt::format("sub_{}", accountID), false);
    }

    void toggleSubscribed(int accountID) {
        if (accountID <= 0) return;
        bool cur = isSubscribed(accountID);
        Mod::get()->setSavedValue(fmt::format("sub_{}", accountID), !cur);
    }
};

static CCLayerColor* makeOneUICard(CCSize size, ccColor3B color = {24, 24, 27}) {
    auto card = CCLayerColor::create(ccc4(color.r, color.g, color.b, 255), size.width, size.height);
    card->ignoreAnchorPointForPosition(false);
    card->setAnchorPoint({0.5f, 0.5f});
    return card;
}

class SamsungAccountPopup : public geode::Popup {
protected:
    int m_targetAccountID = 0;
    std::string m_targetName;
    std::function<void(int)> m_onFilterByChannel;
    std::function<void()> m_onRefresh;

    bool init(int targetAccountID, std::string targetName, std::function<void(int)> onFilter, std::function<void()> onRefresh) {
        if (!Popup::init(360.f, 255.f)) return false;

        m_targetAccountID = targetAccountID;
        m_targetName = std::move(targetName);
        m_onFilterByChannel = std::move(onFilter);
        m_onRefresh = std::move(onRefresh);

        auto winSize = m_mainLayer->getContentSize();
        m_bgSprite->setVisible(false);

        auto bg = makeOneUICard(winSize, {14, 14, 16});
        bg->setPosition(winSize / 2);
        m_mainLayer->addChild(bg, -1);

        auto topBar = makeOneUICard({winSize.width - 20.f, 64.f}, {28, 28, 32});
        topBar->setPosition({winSize.width / 2, winSize.height - 46.f});
        m_mainLayer->addChild(topBar);

        auto gm = GameManager::sharedState();
        auto playerIcon = SimplePlayer::create(gm->getPlayerFrame());
        playerIcon->setColor(gm->colorForIdx(gm->getPlayerColor()));
        playerIcon->setSecondColor(gm->colorForIdx(gm->getPlayerColor2()));
        if (gm->getPlayerGlow()) {
            playerIcon->setGlowOutline(gm->colorForIdx(gm->getPlayerGlowColor()));
        }
        playerIcon->setScale(0.95f);
        playerIcon->setPosition({36.f, 32.f});
        topBar->addChild(playerIcon);

        bool isSelf = (m_targetAccountID == 0 || m_targetAccountID == GJAccountManager::sharedState()->m_accountID);
        std::string displayName = isSelf ? GJAccountManager::sharedState()->m_username : m_targetName;
        if (displayName.empty()) displayName = "Jugador GD";

        auto nameLbl = CCLabelBMFont::create(cleanForBMFont(displayName).c_str(), "goldFont.fnt");
        nameLbl->setAnchorPoint({0.f, 0.5f});
        nameLbl->setScale(0.65f);
        nameLbl->setPosition({64.f, 41.f});
        topBar->addChild(nameLbl);

        std::string subText = isSelf ? "One UI Panel  |  Cuenta GD" : fmt::format("Canal GD  |  ID {}", m_targetAccountID);
        auto subLbl = CCLabelBMFont::create(subText.c_str(), "chatFont.fnt");
        subLbl->setAnchorPoint({0.f, 0.5f});
        subLbl->setColor({170, 170, 180});
        subLbl->setScale(0.75f);
        subLbl->setPosition({64.f, 20.f});
        topBar->addChild(subLbl);

        auto menu = CCMenu::create();
        menu->setPosition({0.f, 0.f});
        m_mainLayer->addChild(menu);

        auto closeSpr = CCSprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
        closeSpr->setScale(0.65f);
        auto closeBtn = CCMenuItemSpriteExtra::create(closeSpr, this, menu_selector(SamsungAccountPopup::onClose));
        closeBtn->setPosition({winSize.width - 18.f, winSize.height - 18.f});
        menu->addChild(closeBtn);

        float curY = winSize.height - 102.f;

        if (!isSelf && m_targetAccountID > 0) {
            bool subbed = GeoTubeManager::get().isSubscribed(m_targetAccountID);
            auto subCard = makeOneUICard({winSize.width - 20.f, 36.f}, subbed ? ccColor3B{40, 40, 46} : ccColor3B{235, 80, 50});
            auto subBtnLbl = CCLabelBMFont::create(subbed ? "SUSCRITO (GRATIS)" : "SUSCRIBIRSE (GRATIS)", "bigFont.fnt");
            subBtnLbl->setScale(0.42f);
            subBtnLbl->setPosition(subCard->getContentSize() / 2);
            subCard->addChild(subBtnLbl);

            auto subBtn = CCMenuItemSpriteExtra::create(subCard, this, menu_selector(SamsungAccountPopup::onToggleSub));
            subBtn->setPosition({winSize.width / 2, curY});
            menu->addChild(subBtn);
            curY -= 44.f;
        }

        int filterID = isSelf ? GJAccountManager::sharedState()->m_accountID : m_targetAccountID;
        auto videosCard = makeOneUICard({winSize.width - 20.f, 36.f}, {32, 32, 38});
        auto videosLbl = CCLabelBMFont::create("VER VIDEOS DE ESTA CUENTA", "bigFont.fnt");
        videosLbl->setScale(0.40f);
        videosLbl->setPosition(videosCard->getContentSize() / 2);
        videosCard->addChild(videosLbl);

        auto videosBtn = CCMenuItemSpriteExtra::create(videosCard, this, menu_selector(SamsungAccountPopup::onViewChannelVideos));
        videosBtn->setTag(filterID);
        videosBtn->setPosition({winSize.width / 2, curY});
        menu->addChild(videosBtn);
        curY -= 44.f;

        auto submitCard = makeOneUICard({winSize.width - 20.f, 36.f}, {32, 32, 38});
        auto submitLbl = CCLabelBMFont::create("ENVIAR VIDEO A REVISION", "bigFont.fnt");
        submitLbl->setScale(0.40f);
        submitLbl->setPosition(submitCard->getContentSize() / 2);
        submitCard->addChild(submitLbl);

        auto submitBtn = CCMenuItemSpriteExtra::create(submitCard, this, menu_selector(SamsungAccountPopup::onSubmitVideo));
        submitBtn->setPosition({winSize.width / 2, curY});
        menu->addChild(submitBtn);
        curY -= 44.f;

        auto reloadCard = makeOneUICard({winSize.width - 20.f, 36.f}, {32, 32, 38});
        auto reloadLbl = CCLabelBMFont::create("RECARGAR LISTA DE VIDEOS", "bigFont.fnt");
        reloadLbl->setScale(0.40f);
        reloadLbl->setPosition(reloadCard->getContentSize() / 2);
        reloadCard->addChild(reloadLbl);

        auto reloadBtn = CCMenuItemSpriteExtra::create(reloadCard, this, menu_selector(SamsungAccountPopup::onReloadList));
        reloadBtn->setPosition({winSize.width / 2, curY});
        menu->addChild(reloadBtn);

        return true;
    }

    void onToggleSub(CCObject*) {
        GeoTubeManager::get().toggleSubscribed(m_targetAccountID);
        if (GeoTubeManager::get().channels.count(m_targetAccountID)) {
            auto handle = GeoTubeManager::get().channels[m_targetAccountID].ytHandle;
            if (!handle.empty() && GeoTubeManager::get().isSubscribed(m_targetAccountID)) {
                CCApplication::sharedApplication()->openURL(fmt::format("https://www.youtube.com/{}?sub_confirmation=1", handle).c_str());
            }
        }
        this->onClose(nullptr);
    }

    void onViewChannelVideos(CCObject* sender) {
        int id = sender->getTag();
        if (m_onFilterByChannel) m_onFilterByChannel(id);
        this->onClose(nullptr);
    }

    void onSubmitVideo(CCObject*) {
        CCApplication::sharedApplication()->openURL(kSubmitFormUrl.c_str());
    }

    void onReloadList(CCObject*) {
        if (m_onRefresh) m_onRefresh();
        this->onClose(nullptr);
    }

public:
    static SamsungAccountPopup* create(int targetAccountID, std::string targetName, std::function<void(int)> onFilter, std::function<void()> onRefresh) {
        auto ret = new SamsungAccountPopup();
        if (ret && ret->init(targetAccountID, std::move(targetName), std::move(onFilter), std::move(onRefresh))) {
            ret->autorelease();
            return ret;
        }
        CC_SAFE_DELETE(ret);
        return nullptr;
    }
};

class GeoTubeLayer : public CCLayer {
protected:
    std::string m_categoryFilter = "all"; // "all", "video", "showcase", "news"
    std::string m_langFilter = "all";     // "all", "es", "en"
    int m_channelFilterID = 0;

    CCLayer* m_gridContainer = nullptr;
    CCMenu* m_tabsMenu = nullptr;
    CCLabelBMFont* m_statusLabel = nullptr;
    CCLabelBMFont* m_filterBadge = nullptr;
    TaskHolder<web::WebResponse> m_listListener;
    std::vector<std::unique_ptr<TaskHolder<web::WebResponse>>> m_thumbListeners;

    bool init() override {
        if (!CCLayer::init()) return false;

        this->setKeypadEnabled(true);
        auto winSize = CCDirector::sharedDirector()->getWinSize();

        auto bg = CCLayerColor::create(ccc4(0, 0, 0, 255), winSize.width, winSize.height);
        this->addChild(bg, -10);

        auto topBar = makeOneUICard({winSize.width, 46.f}, {16, 16, 18});
        topBar->setPosition({winSize.width / 2, winSize.height - 23.f});
        this->addChild(topBar, 5);

        auto topMenu = CCMenu::create();
        topMenu->setPosition({0.f, 0.f});
        topBar->addChild(topMenu);

        auto backSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_03_001.png");
        backSpr->setScale(0.75f);
        auto backBtn = CCMenuItemSpriteExtra::create(backSpr, this, menu_selector(GeoTubeLayer::onBack));
        backBtn->setPosition({24.f, 23.f});
        topMenu->addChild(backBtn);

        auto logoSpr = CCSprite::create("logo.png"_spr);
        if (logoSpr) {
            logoSpr->setScale(32.f / logoSpr->getContentWidth());
            logoSpr->setPosition({60.f, 23.f});
            topBar->addChild(logoSpr);
        }

        auto titleLbl = CCLabelBMFont::create("GeoTube", "bigFont.fnt");
        titleLbl->setAnchorPoint({0.f, 0.5f});
        titleLbl->setScale(0.60f);
        titleLbl->setPosition({82.f, 23.f});
        topBar->addChild(titleLbl);

        auto refreshSpr = CCSprite::createWithSpriteFrameName("GJ_updateBtn_001.png");
        refreshSpr->setScale(0.65f);
        auto refreshBtn = CCMenuItemSpriteExtra::create(refreshSpr, this, menu_selector(GeoTubeLayer::onRefreshClick));
        refreshBtn->setPosition({winSize.width - 24.f, 23.f});
        topMenu->addChild(refreshBtn);

        auto filterBar = makeOneUICard({winSize.width, 34.f}, {10, 10, 12});
        filterBar->setPosition({winSize.width / 2, winSize.height - 63.f});
        this->addChild(filterBar, 4);

        m_tabsMenu = CCMenu::create();
        m_tabsMenu->setPosition({0.f, 0.f});
        filterBar->addChild(m_tabsMenu);

        auto bottomBar = makeOneUICard({winSize.width, 40.f}, {18, 18, 21});
        bottomBar->setPosition({winSize.width / 2, 20.f});
        this->addChild(bottomBar, 5);

        auto bottomMenu = CCMenu::create();
        bottomMenu->setPosition({0.f, 0.f});
        bottomBar->addChild(bottomMenu);

        auto gm = GameManager::sharedState();
        auto accountCard = makeOneUICard({220.f, 30.f}, {30, 30, 35});
        auto miniIcon = SimplePlayer::create(gm->getPlayerFrame());
        miniIcon->setColor(gm->colorForIdx(gm->getPlayerColor()));
        miniIcon->setSecondColor(gm->colorForIdx(gm->getPlayerColor2()));
        miniIcon->setScale(0.55f);
        miniIcon->setPosition({20.f, 15.f});
        accountCard->addChild(miniIcon);

        std::string userStr = GJAccountManager::sharedState()->m_username;
        if (userStr.empty()) userStr = "Mi Cuenta GD";
        auto userLbl = CCLabelBMFont::create(cleanForBMFont(userStr).c_str(), "bigFont.fnt");
        userLbl->setAnchorPoint({0.f, 0.5f});
        userLbl->setScale(0.38f);
        userLbl->setPosition({38.f, 15.f});
        accountCard->addChild(userLbl);

        auto accountBtn = CCMenuItemSpriteExtra::create(accountCard, this, menu_selector(GeoTubeLayer::onOpenSelfPanel));
        accountBtn->setPosition({120.f, 20.f});
        bottomMenu->addChild(accountBtn);

        m_filterBadge = CCLabelBMFont::create("Todos los canales", "chatFont.fnt");
        m_filterBadge->setAnchorPoint({1.f, 0.5f});
        m_filterBadge->setColor({180, 180, 190});
        m_filterBadge->setScale(0.8f);
        m_filterBadge->setPosition({winSize.width - 16.f, 20.f});
        bottomBar->addChild(m_filterBadge);

        m_gridContainer = CCLayer::create();
        this->addChild(m_gridContainer, 1);

        m_statusLabel = CCLabelBMFont::create("Cargando videos de GeoTube...", "bigFont.fnt");
        m_statusLabel->setScale(0.45f);
        m_statusLabel->setColor({160, 160, 170});
        m_statusLabel->setPosition({winSize.width / 2, winSize.height / 2});
        this->addChild(m_statusLabel, 2);

        rebuildTabs();
        fetchVideos();

        return true;
    }

    CCMenuItemSpriteExtra* makePillButton(std::string const& text, bool active, ccColor3B activeColor, SEL_MenuHandler selector, int tag) {
        auto pill = makeOneUICard({68.f, 22.f}, active ? activeColor : ccColor3B{32, 32, 36});
        auto lbl = CCLabelBMFont::create(text.c_str(), "bigFont.fnt");
        lbl->setScale(0.31f);
        lbl->setColor(active ? ccColor3B{255, 255, 255} : ccColor3B{185, 185, 195});
        lbl->setPosition(pill->getContentSize() / 2);
        pill->addChild(lbl);

        auto btn = CCMenuItemSpriteExtra::create(pill, this, selector);
        btn->setTag(tag);
        return btn;
    }

    void rebuildTabs() {
        m_tabsMenu->removeAllChildren();
        auto winSize = CCDirector::sharedDirector()->getWinSize();
        float y = 17.f;

        auto btnAll = makePillButton("Todo", m_categoryFilter == "all", {235, 95, 55}, menu_selector(GeoTubeLayer::onCategoryTab), 0);
        btnAll->setPosition({44.f, y});
        m_tabsMenu->addChild(btnAll);

        auto btnVid = makePillButton("Videos", m_categoryFilter == "video", {235, 95, 55}, menu_selector(GeoTubeLayer::onCategoryTab), 1);
        btnVid->setPosition({118.f, y});
        m_tabsMenu->addChild(btnVid);

        auto btnShow = makePillButton("Showcase", m_categoryFilter == "showcase", {240, 145, 45}, menu_selector(GeoTubeLayer::onCategoryTab), 3);
        btnShow->setPosition({192.f, y});
        m_tabsMenu->addChild(btnShow);

        auto btnNews = makePillButton("Noticias", m_categoryFilter == "news", {225, 65, 115}, menu_selector(GeoTubeLayer::onCategoryTab), 2);
        btnNews->setPosition({266.f, y});
        m_tabsMenu->addChild(btnNews);

        auto btnLangAll = makePillButton("Idiomas", m_langFilter == "all", {70, 130, 230}, menu_selector(GeoTubeLayer::onLangTab), 0);
        btnLangAll->setPosition({winSize.width - 192.f, y});
        m_tabsMenu->addChild(btnLangAll);

        auto btnLangEs = makePillButton("Espanol", m_langFilter == "es", {70, 130, 230}, menu_selector(GeoTubeLayer::onLangTab), 1);
        btnLangEs->setPosition({winSize.width - 118.f, y});
        m_tabsMenu->addChild(btnLangEs);

        auto btnLangEn = makePillButton("English", m_langFilter == "en", {70, 130, 230}, menu_selector(GeoTubeLayer::onLangTab), 2);
        btnLangEn->setPosition({winSize.width - 44.f, y});
        m_tabsMenu->addChild(btnLangEn);
    }

    void onCategoryTab(CCObject* sender) {
        int tag = sender->getTag();
        if (tag == 0) m_categoryFilter = "all";
        else if (tag == 1) m_categoryFilter = "video";
        else if (tag == 3) m_categoryFilter = "showcase";
        else if (tag == 2) m_categoryFilter = "news";
        rebuildTabs();
        rebuildGrid();
    }

    void onLangTab(CCObject* sender) {
        int tag = sender->getTag();
        if (tag == 0) m_langFilter = "all";
        else if (tag == 1) m_langFilter = "es";
        else if (tag == 2) m_langFilter = "en";
        rebuildTabs();
        rebuildGrid();
    }

    void fetchVideos() {
        m_statusLabel->setVisible(true);
        m_statusLabel->setString("Cargando videos de GeoTube...");

        auto req = web::WebRequest();
        m_listListener.spawn(
            req.get(kVideosUrl),
            [this](web::WebResponse res) {
                if (!res.ok()) {
                    m_statusLabel->setString(fmt::format("Error HTTP {} al cargar videos.json", res.code()).c_str());
                    return;
                }
                auto strRes = res.string();
                if (!strRes.isOk()) {
                    m_statusLabel->setString("Error leyendo respuesta de videos.json");
                    return;
                }
                if (!GeoTubeManager::get().parseJson(strRes.unwrap())) {
                    m_statusLabel->setString("Error de formato en videos.json");
                    return;
                }
                rebuildGrid();
            }
        );
    }

    void rebuildGrid() {
        m_gridContainer->removeAllChildren();
        m_thumbListeners.clear();

        auto winSize = CCDirector::sharedDirector()->getWinSize();
        std::vector<GeoVideoItem> filtered;

        for (auto const& item : GeoTubeManager::get().items) {
            if (m_categoryFilter != "all" && item.category != m_categoryFilter) continue;
            if (m_langFilter != "all" && item.lang != m_langFilter) continue;
            if (m_channelFilterID > 0 && item.gdAccountID != m_channelFilterID) continue;
            filtered.push_back(item);
        }

        if (m_channelFilterID > 0) {
            m_filterBadge->setString(fmt::format("Canal ID: {} (Toca recargar para limpiar)", m_channelFilterID).c_str());
        } else {
            m_filterBadge->setString(fmt::format("{} videos disponibles", filtered.size()).c_str());
        }

        if (filtered.empty()) {
            m_statusLabel->setVisible(true);
            m_statusLabel->setString("No hay videos en esta categoria todavia.");
            return;
        }

        m_statusLabel->setVisible(false);

        auto gridMenu = CCMenu::create();
        gridMenu->setPosition({0.f, 0.f});
        m_gridContainer->addChild(gridMenu);

        int cols = 3;
        float marginX = 16.f;
        float gapX = 12.f;
        float gapY = 12.f;
        float cardW = (winSize.width - marginX * 2 - gapX * (cols - 1)) / cols;
        float cardH = 104.f;
        float startY = winSize.height - 92.f - cardH / 2;

        int maxVisible = std::min<int>(static_cast<int>(filtered.size()), 6);
        for (int i = 0; i < maxVisible; ++i) {
            auto const& item = filtered[i];
            int row = i / cols;
            int col = i % cols;

            float cx = marginX + cardW / 2 + col * (cardW + gapX);
            float cy = startY - row * (cardH + gapY);

            auto card = makeOneUICard({cardW, cardH}, {22, 22, 25});

            float thumbH = 62.f;
            auto thumbBox = makeOneUICard({cardW - 8.f, thumbH}, {12, 12, 14});
            thumbBox->setPosition({cardW / 2, cardH - thumbH / 2 - 4.f});
            card->addChild(thumbBox);

            std::string catTag = "VIDEO";
            if (item.category == "showcase") catTag = "SHOWCASE";
            else if (item.category == "news") catTag = "NOTICIAS";

            std::string badgeTxt = fmt::format("{} | {} | {}", catTag, item.lang == "es" ? "ES" : "EN",
                item.source == "community" ? "COMUNIDAD" : "OFICIAL");
            auto badgeLbl = CCLabelBMFont::create(badgeTxt.c_str(), "bigFont.fnt");
            badgeLbl->setAnchorPoint({1.f, 1.f});
            badgeLbl->setScale(0.20f);
            badgeLbl->setColor(item.source == "community" ? ccColor3B{120, 240, 140} : ccColor3B{255, 195, 95});
            badgeLbl->setPosition({cardW - 8.f, cardH - 6.f});
            card->addChild(badgeLbl, 3);

            loadThumbnailInto(thumbBox, item.id);

            std::string shortTitle = cleanForBMFont(item.title);
            if (shortTitle.size() > 36) shortTitle = shortTitle.substr(0, 33) + "...";

            auto titleLbl = CCLabelBMFont::create(shortTitle.c_str(), "chatFont.fnt");
            titleLbl->setAnchorPoint({0.f, 0.5f});
            titleLbl->setScale(0.68f);
            titleLbl->setPosition({6.f, 24.f});
            card->addChild(titleLbl);

            std::string authorInfo = cleanForBMFont(fmt::format("{}  (@{})", item.author, item.gdAccount));
            auto authorLbl = CCLabelBMFont::create(authorInfo.c_str(), "chatFont.fnt");
            authorLbl->setAnchorPoint({0.f, 0.5f});
            authorLbl->setColor({165, 165, 175});
            authorLbl->setScale(0.58f);
            authorLbl->setPosition({6.f, 10.f});
            card->addChild(authorLbl);

            auto btn = CCMenuItemSpriteExtra::create(card, this, menu_selector(GeoTubeLayer::onOpenVideo));
            btn->setTag(i);
            btn->setUserObject("video_id", CCString::create(item.id));
            btn->setPosition({cx, cy});
            gridMenu->addChild(btn);

            if (item.gdAccountID > 0) {
                auto chPill = makeOneUICard({46.f, 14.f}, {42, 42, 48});
                auto chLbl = CCLabelBMFont::create("Canal", "bigFont.fnt");
                chLbl->setScale(0.22f);
                chLbl->setPosition(chPill->getContentSize() / 2);
                chPill->addChild(chLbl);

                auto chBtn = CCMenuItemSpriteExtra::create(chPill, this, menu_selector(GeoTubeLayer::onOpenCreatorPanel));
                chBtn->setTag(item.gdAccountID);
                chBtn->setUserObject("author_name", CCString::create(item.author));
                chBtn->setPosition({cx + cardW / 2 - 28.f, cy - cardH / 2 + 10.f});
                gridMenu->addChild(chBtn);
            }
        }
    }

    void loadThumbnailInto(CCNode* container, std::string const& videoId) {
        auto& cache = GeoTubeManager::get().thumbCache;
        auto attachSprite = [container](CCTexture2D* tex) {
            if (!tex || !container) return;
            auto spr = CCSprite::createWithTexture(tex);
            if (!spr) return;
            auto boxSize = container->getContentSize();
            float sx = boxSize.width / spr->getContentWidth();
            float sy = boxSize.height / spr->getContentHeight();
            spr->setScale(std::min(sx, sy));
            spr->setPosition(boxSize / 2);
            container->addChild(spr, 1);
        };

        if (cache.count(videoId) && cache[videoId]) {
            attachSprite(cache[videoId]);
            return;
        }

        std::string url = fmt::format("https://img.youtube.com/vi/{}/mqdefault.jpg", videoId);
        auto holder = std::make_unique<TaskHolder<web::WebResponse>>();
        auto req = web::WebRequest();
        holder->spawn(
            req.get(url),
            [videoId, attachSprite](web::WebResponse res) {
                if (!res.ok()) return;
                auto const& data = res.data();
                if (data.empty()) return;

                auto img = new CCImage();
                if (img->initWithImageData(const_cast<uint8_t*>(data.data()), data.size())) {
                    auto tex = new CCTexture2D();
                    if (tex->initWithImage(img)) {
                        tex->retain();
                        GeoTubeManager::get().thumbCache[videoId] = tex;
                        attachSprite(tex);
                    }
                    tex->release();
                }
                img->release();
            }
        );
        m_thumbListeners.push_back(std::move(holder));
    }

    void onOpenVideo(CCObject* sender) {
        auto node = static_cast<CCNode*>(sender);
        if (auto strObj = static_cast<CCString*>(node->getUserObject("video_id"))) {
            std::string url = fmt::format("https://www.youtube.com/watch?v={}", strObj->getCString());
            CCApplication::sharedApplication()->openURL(url.c_str());
        }
    }

    void onOpenCreatorPanel(CCObject* sender) {
        auto node = static_cast<CCNode*>(sender);
        int id = node->getTag();
        std::string name = "Creador GD";
        if (auto strObj = static_cast<CCString*>(node->getUserObject("author_name"))) {
            name = strObj->getCString();
        }
        SamsungAccountPopup::create(
            id,
            name,
            [this](int filterId) {
                m_channelFilterID = filterId;
                rebuildGrid();
            },
            [this]() {
                m_channelFilterID = 0;
                fetchVideos();
            }
        )->show();
    }

    void onOpenSelfPanel(CCObject*) {
        SamsungAccountPopup::create(
            0,
            GJAccountManager::sharedState()->m_username,
            [this](int filterId) {
                m_channelFilterID = filterId;
                rebuildGrid();
            },
            [this]() {
                m_channelFilterID = 0;
                fetchVideos();
            }
        )->show();
    }

    void onRefreshClick(CCObject*) {
        m_channelFilterID = 0;
        fetchVideos();
    }

    void onBack(CCObject*) {
        CCDirector::sharedDirector()->popSceneWithTransition(0.25f, PopTransition::kPopTransitionFade);
    }

    void keyBackClicked() override {
        onBack(nullptr);
    }

public:
    static GeoTubeLayer* create() {
        auto ret = new GeoTubeLayer();
        if (ret && ret->init()) {
            ret->autorelease();
            return ret;
        }
        CC_SAFE_DELETE(ret);
        return nullptr;
    }

    static CCScene* scene() {
        auto scene = CCScene::create();
        scene->addChild(GeoTubeLayer::create());
        return scene;
    }
};

class $modify(GeoTubeMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;

        if (auto bottomMenu = this->getChildByID("bottom-menu")) {
            auto iconSpr = CCSprite::create("logo.png"_spr);
            if (!iconSpr) {
                iconSpr = CCSprite::createWithSpriteFrameName("GJ_playBtn2_001.png");
            }
            iconSpr->setScale(26.f / iconSpr->getContentWidth());

            auto circleSpr = CircleButtonSprite::create(iconSpr, CircleBaseColor::Pink, CircleBaseSize::MediumAlt);
            auto btn = CCMenuItemSpriteExtra::create(circleSpr, this, menu_selector(GeoTubeMenuLayer::onOpenGeoTube));
            btn->setID("geotube-button"_spr);
            btn->setZOrder(999);
            bottomMenu->addChild(btn);
            bottomMenu->updateLayout();
        }

        return true;
    }

    void onOpenGeoTube(CCObject*) {
        CCDirector::sharedDirector()->pushScene(CCTransitionFade::create(0.25f, GeoTubeLayer::scene()));
    }
};

class $modify(GeoTubeProfilePage, ProfilePage) {
    void loadPageFromUserInfo(GJUserScore* score) {
        ProfilePage::loadPageFromUserInfo(score);
        if (!score) return;

        int accountID = score->m_accountID;
        if (!GeoTubeManager::get().channels.count(accountID)) return;

        if (auto leftMenu = m_mainLayer->getChildByID("left-menu")) {
            if (leftMenu->getChildByID("geotube-profile-btn"_spr)) return;

            auto iconSpr = CCSprite::create("logo.png"_spr);
            if (!iconSpr) {
                iconSpr = CCSprite::createWithSpriteFrameName("GJ_playBtn2_001.png");
            }
            iconSpr->setScale(22.f / iconSpr->getContentWidth());

            auto circleSpr = CircleButtonSprite::create(iconSpr, CircleBaseColor::Pink, CircleBaseSize::Small);
            auto btn = CCMenuItemSpriteExtra::create(circleSpr, this, menu_selector(GeoTubeProfilePage::onOpenChannelFromProfile));
            btn->setID("geotube-profile-btn"_spr);
            btn->setTag(accountID);
            btn->setUserObject("author_name", CCString::create(score->m_userName));
            leftMenu->addChild(btn);
            leftMenu->updateLayout();
        }
    }

    void onOpenChannelFromProfile(CCObject* sender) {
        auto node = static_cast<CCNode*>(sender);
        int id = node->getTag();
        std::string name = "Creador GD";
        if (auto strObj = static_cast<CCString*>(node->getUserObject("author_name"))) {
            name = strObj->getCString();
        }
        SamsungAccountPopup::create(id, name, nullptr, nullptr)->show();
    }
};
