#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/ProfilePage.hpp>
#include <Geode/utils/web.hpp>
#include <Geode/ui/ScrollLayer.hpp>
#include <Geode/ui/SimpleAxisLayout.hpp>
#include <matjson.hpp>

using namespace geode::prelude;

struct GeoChannel {
    std::string author;
    std::string ytHandle;
    std::string gdAccount;
    int gdAccountID = 0;
    std::string avatar;
    std::string banner;
};

struct GeoVideo {
    std::string id;
    std::string title;
    int gdAccountID = 0;
    std::string category; // "video" or "news"
    std::string lang;     // "es" or "en"
    std::string source;   // "community" or "official"
    int hype = 0;
};

static const std::string DATABASE_URL =
    "https://raw.githubusercontent.com/gael2ian2-blip/GeoTube/main/videos.json";

// Helper to create rounded/clean dark cards (Samsung One UI style)
static CCLayerColor* createCard(CCSize size, ccColor3B rgb, GLubyte opacity = 255) {
    auto card = CCLayerColor::create({rgb.r, rgb.g, rgb.b, opacity}, size.width, size.height);
    card->ignoreAnchorPointForPosition(false);
    card->setAnchorPoint({0.5f, 0.5f});
    return card;
}

// Forward declaration
class GeoTubeLayer;

// Samsung One UI Tablet/Phone Style Quick Panel & Profile Sheet
class SamsungProfilePopup : public geode::Popup<int, std::string, std::map<int, GeoChannel>, std::vector<GeoVideo>, std::function<void(int)>> {
protected:
    int m_targetAccountID = 0;
    std::string m_targetName;
    std::map<int, GeoChannel> m_channels;
    std::vector<GeoVideo> m_videos;
    std::function<void(int)> m_onFilterByChannel;

    bool setup(
        int accountID,
        std::string name,
        std::map<int, GeoChannel> channels,
        std::vector<GeoVideo> videos,
        std::function<void(int)> onFilterByChannel
    ) override {
        m_targetAccountID = accountID;
        m_targetName = name;
        m_channels = std::move(channels);
        m_videos = std::move(videos);
        m_onFilterByChannel = std::move(onFilterByChannel);

        auto winSize = m_mainLayer->getContentSize();

        // Hide default wood/blue GD popup bg and replace with Samsung One UI Dark Card
        if (m_bgSprite) {
            m_bgSprite->setVisible(false);
        }

        // Outer AMOLED border + Dark One UI Surface (#141416)
        auto borderCard = createCard(winSize, {45, 45, 50}, 255);
        borderCard->setPosition(winSize / 2);
        m_mainLayer->addChild(borderCard, -2);

        auto mainCard = createCard({winSize.width - 4.f, winSize.height - 4.f}, {18, 18, 22}, 255);
        mainCard->setPosition(winSize / 2);
        m_mainLayer->addChild(mainCard, -1);

        // Top pill handle (like Samsung tablet sheet)
        auto pill = createCard({44.f, 4.f}, {90, 90, 100}, 255);
        pill->setPosition({winSize.width / 2, winSize.height - 10.f});
        m_mainLayer->addChild(pill);

        bool isSelf = (accountID == GJAccountManager::sharedState()->m_accountID);
        bool hasChannel = m_channels.count(accountID) > 0;

        // Profile Header Block (#222228)
        auto headerBox = createCard({winSize.width - 32.f, 68.f}, {30, 30, 36}, 255);
        headerBox->setPosition({winSize.width / 2, winSize.height - 54.f});
        m_mainLayer->addChild(headerBox);

        auto gm = GameManager::sharedState();
        auto playerIcon = SimplePlayer::create(gm->getPlayerFrame());
        playerIcon->setColor(gm->colorForIdx(gm->getPlayerColor()));
        playerIcon->setSecondColor(gm->colorForIdx(gm->getPlayerColor2()));
        if (gm->getPlayerGlow()) {
            playerIcon->setGlowOutline(gm->colorForIdx(gm->getPlayerGlowColor()));
        }
        playerIcon->setScale(0.95f);
        playerIcon->setPosition({44.f, headerBox->getContentSize().height / 2});
        headerBox->addChild(playerIcon);

        std::string displayTitle = hasChannel ? m_channels[accountID].author : m_targetName;
        if (displayTitle.empty()) displayTitle = "Jugador de GD";

        auto nameLabel = CCLabelBMFont::create(displayTitle.c_str(), "bigFont.fnt");
        nameLabel->setAnchorPoint({0.f, 0.5f});
        nameLabel->setScale(0.52f);
        nameLabel->setPosition({76.f, headerBox->getContentSize().height / 2 + 11.f});
        headerBox->addChild(nameLabel);

        std::string subText = hasChannel
            ? fmt::format("GD: {}  |  YouTube: {}", m_channels[accountID].gdAccount, m_channels[accountID].ytHandle)
            : (isSelf ? "Cuenta de Geometry Dash vinculada" : fmt::format("Account ID: {}", accountID));

        auto subLabel = CCLabelBMFont::create(subText.c_str(), "chatFont.fnt");
        subLabel->setAnchorPoint({0.f, 0.5f});
        subLabel->setScale(0.68f);
        subLabel->setColor({170, 175, 185});
        subLabel->setPosition({76.f, headerBox->getContentSize().height / 2 - 11.f});
        headerBox->addChild(subLabel);

        // Subscribe button (100% Free - Local + YouTube channel open)
        if (hasChannel) {
            std::string subKey = fmt::format("sub_{}", accountID);
            bool isSubbed = Mod::get()->getSavedValue<bool>(subKey, false);

            auto subBtnBg = createCard({104.f, 28.f}, isSubbed ? ccColor3B{55, 55, 65} : ccColor3B{255, 110, 64}, 255);
            auto subLbl = CCLabelBMFont::create(isSubbed ? "Suscrito" : "Suscribirse", "bigFont.fnt");
            subLbl->setScale(0.36f);
            subLbl->setPosition(subBtnBg->getContentSize() / 2);
            subBtnBg->addChild(subLbl);

            auto subMenu = CCMenu::create();
            subMenu->setPosition({winSize.width - 80.f, winSize.height - 54.f});
            auto subItem = CCMenuItemSpriteExtra::create(
                subBtnBg, this, menu_selector(SamsungProfilePopup::onToggleSub)
            );
            subMenu->addChild(subItem);
            m_mainLayer->addChild(subMenu);
        }

        // Count videos created by this account
        int count = 0;
        for (auto const& v : m_videos) {
            if (v.gdAccountID == accountID) count++;
        }

        // Quick Action Tiles (Samsung One UI Grid)
        auto menu = CCMenu::create();
        menu->setPosition({0.f, 0.f});
        m_mainLayer->addChild(menu);

        // Tile 1: View Creator's Videos in GeoTube
        auto tile1 = createCard({(winSize.width - 42.f) / 2.f, 54.f}, {34, 34, 42}, 255);
        auto t1Title = CCLabelBMFont::create(
            fmt::format("Ver videos ({})", count).c_str(), "bigFont.fnt"
        );
        t1Title->setScale(0.42f);
        t1Title->setPosition({tile1->getContentSize().width / 2, 34.f});
        tile1->addChild(t1Title);

        auto t1Sub = CCLabelBMFont::create("Filtrar este canal en GeoTube", "chatFont.fnt");
        t1Sub->setScale(0.6f);
        t1Sub->setColor({160, 165, 175});
        t1Sub->setPosition({tile1->getContentSize().width / 2, 16.f});
        tile1->addChild(t1Sub);

        auto btnTile1 = CCMenuItemSpriteExtra::create(
            tile1, this, menu_selector(SamsungProfilePopup::onViewChannelVideos)
        );
        btnTile1->setPosition({16.f + tile1->getContentSize().width / 2, winSize.height - 125.f});
        menu->addChild(btnTile1);

        // Tile 2: Submit a Video for Review (GitHub Issues / Community)
        auto tile2 = createCard({(winSize.width - 42.f) / 2.f, 54.f}, {34, 34, 42}, 255);
        auto t2Title = CCLabelBMFont::create("Enviar Video", "bigFont.fnt");
        t2Title->setScale(0.42f);
        t2Title->setColor({255, 175, 95});
        t2Title->setPosition({tile2->getContentSize().width / 2, 34.f});
        tile2->addChild(t2Title);

        auto t2Sub = CCLabelBMFont::create("Mandar link a revision", "chatFont.fnt");
        t2Sub->setScale(0.6f);
        t2Sub->setColor({160, 165, 175});
        t2Sub->setPosition({tile2->getContentSize().width / 2, 16.f});
        tile2->addChild(t2Sub);

        auto btnTile2 = CCMenuItemSpriteExtra::create(
            tile2, this, menu_selector(SamsungProfilePopup::onSubmitVideo)
        );
        btnTile2->setPosition({winSize.width - 16.f - tile2->getContentSize().width / 2, winSize.height - 125.f});
        menu->addChild(btnTile2);

        // Footer info pill
        auto infoLbl = CCLabelBMFont::create(
            "GeoTube One UI Mode  |  100% Gratis y Moderado", "chatFont.fnt"
        );
        infoLbl->setScale(0.62f);
        infoLbl->setColor({120, 125, 135});
        infoLbl->setPosition({winSize.width / 2, 22.f});
        m_mainLayer->addChild(infoLbl);

        return true;
    }

    void onToggleSub(CCObject*) {
        std::string subKey = fmt::format("sub_{}", m_targetAccountID);
        bool current = Mod::get()->getSavedValue<bool>(subKey, false);
        Mod::get()->setSavedValue(subKey, !current);

        if (!current && m_channels.count(m_targetAccountID)) {
            auto handle = m_channels[m_targetAccountID].ytHandle;
            if (!handle.empty()) {
                std::string url = fmt::format("https://www.youtube.com/{}?sub_confirmation=1", handle);
                CCApplication::sharedApplication()->openURL(url.c_str());
            }
        }
        FLAlertLayer::create(
            "GeoTube",
            !current ? "Te has suscrito a este canal en GeoTube." : "Suscripcion cancelada.",
            "OK"
        )->show();
        this->onClose(nullptr);
    }

    void onViewChannelVideos(CCObject*) {
        if (m_onFilterByChannel) {
            m_onFilterByChannel(m_targetAccountID);
        }
        this->onClose(nullptr);
    }

    void onSubmitVideo(CCObject*) {
        CCApplication::sharedApplication()->openURL(
            "https://github.com/gael2ian2-blip/GeoTube/issues/new"
        );
    }

public:
    static SamsungProfilePopup* create(
        int accountID,
        std::string const& name,
        std::map<int, GeoChannel> const& channels,
        std::vector<GeoVideo> const& videos,
        std::function<void(int)> onFilterByChannel
    ) {
        auto ret = new SamsungProfilePopup();
        if (ret && ret->initAnchored(380.f, 210.f, accountID, name, channels, videos, std::move(onFilterByChannel))) {
            ret->autorelease();
            return ret;
        }
        CC_SAFE_DELETE(ret);
        return nullptr;
    }
};

// Fullscreen 1920x1080 Native AMOLED Black GeoTube Layer
class GeoTubeLayer : public CCLayer {
protected:
    std::vector<GeoVideo> m_allVideos;
    std::map<int, GeoChannel> m_channels;

    // Filters
    std::string m_selectedCategory = "all"; // "all", "video", "news"
    std::string m_selectedLang = "all";     // "all", "es", "en"
    int m_filterAccountID = 0;              // 0 = all creators

    ScrollLayer* m_scrollLayer = nullptr;
    CCLabelBMFont* m_statusLabel = nullptr;
    CCMenu* m_catMenu = nullptr;
    CCMenu* m_langMenu = nullptr;

    EventListener<web::WebTask> m_dbListener;
    std::vector<std::shared_ptr<EventListener<web::WebTask>>> m_thumbListeners;

    bool init() override {
        if (!CCLayer::init()) return false;

        auto winSize = CCDirector::sharedDirector()->getWinSize();

        // 1. Pure Samsung AMOLED Black Background (#000000)
        auto amoledBg = CCLayerColor::create({0, 0, 0, 255}, winSize.width, winSize.height);
        this->addChild(amoledBg, -10);

        // 2. Top Navigation Bar (#0F0F12)
        float topBarH = 44.f;
        auto topBar = CCLayerColor::create({15, 15, 18, 255}, winSize.width, topBarH);
        topBar->setPosition({0.f, winSize.height - topBarH});
        this->addChild(topBar, 5);

        auto topDivider = CCLayerColor::create({35, 35, 42, 255}, winSize.width, 1.f);
        topDivider->setPosition({0.f, winSize.height - topBarH});
        this->addChild(topDivider, 6);

        auto topMenu = CCMenu::create();
        topMenu->setPosition({0.f, 0.f});
        this->addChild(topMenu, 10);

        // Back Button
        auto backSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_03_001.png");
        backSpr->setScale(0.75f);
        auto backBtn = CCMenuItemSpriteExtra::create(backSpr, this, menu_selector(GeoTubeLayer::onBack));
        backBtn->setPosition({24.f, winSize.height - topBarH / 2});
        topMenu->addChild(backBtn);

        // GeoTube Logo + Brand Name
        auto logoSpr = CCSprite::create("logo.png"_spr);
        if (!logoSpr) logoSpr = CCSprite::createWithSpriteFrameName("GJ_playBtn2_001.png");
        logoSpr->setScale(0.18f);
        logoSpr->setPosition({58.f, winSize.height - topBarH / 2});
        this->addChild(logoSpr, 10);

        auto brandLbl = CCLabelBMFont::create("GeoTube", "bigFont.fnt");
        brandLbl->setScale(0.52f);
        brandLbl->setAnchorPoint({0.f, 0.5f});
        brandLbl->setPosition({76.f, winSize.height - topBarH / 2});
        this->addChild(brandLbl, 10);

        // Refresh Button (top right)
        auto refSpr = CCSprite::createWithSpriteFrameName("GJ_updateBtn_001.png");
        refSpr->setScale(0.6f);
        auto refBtn = CCMenuItemSpriteExtra::create(refSpr, this, menu_selector(GeoTubeLayer::onRefresh));
        refBtn->setPosition({winSize.width - 24.f, winSize.height - topBarH / 2});
        topMenu->addChild(refBtn);

        // 3. Filter Bar (Category: Videos | Noticias [center] | Idioma: Todos / Español / Inglés)
        float filterBarH = 32.f;
        float filterY = winSize.height - topBarH - filterBarH / 2;
        auto filterBg = CCLayerColor::create({10, 10, 12, 255}, winSize.width, filterBarH);
        filterBg->setPosition({0.f, winSize.height - topBarH - filterBarH});
        this->addChild(filterBg, 4);

        m_catMenu = CCMenu::create();
        m_catMenu->setPosition({0.f, 0.f});
        this->addChild(m_catMenu, 10);

        rebuildFilterButtons();

        // 4. Bottom Samsung One UI Account Bar
        float bottomBarH = 38.f;
        auto bottomBar = CCLayerColor::create({16, 16, 20, 255}, winSize.width, bottomBarH);
        bottomBar->setPosition({0.f, 0.f});
        this->addChild(bottomBar, 5);

        auto bottomLine = CCLayerColor::create({38, 38, 45, 255}, winSize.width, 1.f);
        bottomLine->setPosition({0.f, bottomBarH});
        this->addChild(bottomLine, 6);

        auto bottomMenu = CCMenu::create();
        bottomMenu->setPosition({0.f, 0.f});
        this->addChild(bottomMenu, 10);

        // User GD Account Pill at Bottom Left
        auto am = GJAccountManager::sharedState();
        auto gm = GameManager::sharedState();
        std::string myUser = am->m_username.empty() ? "Tu Cuenta GD" : std::string(am->m_username);

        auto accountPill = createCard({175.f, 28.f}, {28, 28, 35}, 255);
        auto miniCube = SimplePlayer::create(gm->getPlayerFrame());
        miniCube->setColor(gm->colorForIdx(gm->getPlayerColor()));
        miniCube->setSecondColor(gm->colorForIdx(gm->getPlayerColor2()));
        miniCube->setScale(0.55f);
        miniCube->setPosition({18.f, 14.f});
        accountPill->addChild(miniCube);

        auto userLbl = CCLabelBMFont::create(myUser.c_str(), "bigFont.fnt");
        userLbl->setAnchorPoint({0.f, 0.5f});
        userLbl->setScale(0.36f);
        userLbl->setPosition({34.f, 14.f});
        accountPill->addChild(userLbl);

        auto myAccountBtn = CCMenuItemSpriteExtra::create(
            accountPill, this, menu_selector(GeoTubeLayer::onOpenMySamsungProfile)
        );
        myAccountBtn->setPosition({96.f, bottomBarH / 2});
        bottomMenu->addChild(myAccountBtn);

        // Reset Channel Filter Button (right side of bottom bar)
        auto allCreatorsPill = createCard({135.f, 26.f}, {28, 28, 35}, 255);
        auto allCreatorsLbl = CCLabelBMFont::create("Todos los canales", "chatFont.fnt");
        allCreatorsLbl->setScale(0.62f);
        allCreatorsLbl->setColor({200, 205, 215});
        allCreatorsLbl->setPosition(allCreatorsPill->getContentSize() / 2);
        allCreatorsPill->addChild(allCreatorsLbl);

        auto resetFilterBtn = CCMenuItemSpriteExtra::create(
            allCreatorsPill, this, menu_selector(GeoTubeLayer::onResetChannelFilter)
        );
        resetFilterBtn->setPosition({winSize.width - 78.f, bottomBarH / 2});
        bottomMenu->addChild(resetFilterBtn);

        // 5. Scrollable Video Grid Area
        float scrollHeight = winSize.height - topBarH - filterBarH - bottomBarH;
        m_scrollLayer = ScrollLayer::create({winSize.width, scrollHeight});
        m_scrollLayer->setPosition({0.f, bottomBarH});
        this->addChild(m_scrollLayer, 1);

        m_statusLabel = CCLabelBMFont::create("Cargando videos de GeoTube...", "bigFont.fnt");
        m_statusLabel->setScale(0.45f);
        m_statusLabel->setColor({160, 160, 170});
        m_statusLabel->setPosition({winSize.width / 2, bottomBarH + scrollHeight / 2});
        this->addChild(m_statusLabel, 8);

        this->setKeypadEnabled(true);
        fetchVideos();

        return true;
    }

    CCMenuItemSpriteExtra* makeFilterPill(
        std::string const& text,
        bool active,
        ccColor3B activeColor,
        SEL_MenuHandler selector,
        int tag
    ) {
        float w = std::max(56.f, static_cast<float>(text.size()) * 6.5f + 18.f);
        auto pill = createCard({w, 22.f}, active ? activeColor : ccColor3B{26, 26, 32}, 255);
        auto lbl = CCLabelBMFont::create(text.c_str(), "bigFont.fnt");
        lbl->setScale(0.32f);
        lbl->setColor(active ? ccColor3B{255, 255, 255} : ccColor3B{180, 185, 195});
        lbl->setPosition(pill->getContentSize() / 2);
        pill->addChild(lbl);

        auto item = CCMenuItemSpriteExtra::create(pill, this, selector);
        item->setTag(tag);
        return item;
    }

    void rebuildFilterButtons() {
        if (!m_catMenu) return;
        m_catMenu->removeAllChildren();

        auto winSize = CCDirector::sharedDirector()->getWinSize();
        float y = winSize.height - 44.f - 16.f;

        // Left group: Videos & Noticias (Noticias right in the middle-left as requested)
        auto btnAllCat = makeFilterPill(
            "Todo", m_selectedCategory == "all", {255, 105, 60},
            menu_selector(GeoTubeLayer::onSelectCategory), 0
        );
        btnAllCat->setPosition({42.f, y});
        m_catMenu->addChild(btnAllCat);

        auto btnVideos = makeFilterPill(
            "Videos", m_selectedCategory == "video", {255, 105, 60},
            menu_selector(GeoTubeLayer::onSelectCategory), 1
        );
        btnVideos->setPosition({110.f, y});
        m_catMenu->addChild(btnVideos);

        // Center Button: NOTICIAS
        auto btnNews = makeFilterPill(
            "Noticias", m_selectedCategory == "news", {235, 75, 115},
            menu_selector(GeoTubeLayer::onSelectCategory), 2
        );
        btnNews->setPosition({winSize.width / 2.f, y});
        m_catMenu->addChild(btnNews);

        // Right group: Idiomas (Todos | Español | Inglés)
        auto btnLangAll = makeFilterPill(
            "Idiomas", m_selectedLang == "all", {65, 140, 255},
            menu_selector(GeoTubeLayer::onSelectLang), 0
        );
        btnLangAll->setPosition({winSize.width - 196.f, y});
        m_catMenu->addChild(btnLangAll);

        auto btnLangEs = makeFilterPill(
            "Espanol", m_selectedLang == "es", {65, 140, 255},
            menu_selector(GeoTubeLayer::onSelectLang), 1
        );
        btnLangEs->setPosition({winSize.width - 120.f, y});
        m_catMenu->addChild(btnLangEs);

        auto btnLangEn = makeFilterPill(
            "Ingles", m_selectedLang == "en", {65, 140, 255},
            menu_selector(GeoTubeLayer::onSelectLang), 2
        );
        btnLangEn->setPosition({winSize.width - 46.f, y});
        m_catMenu->addChild(btnLangEn);
    }

    void onSelectCategory(CCObject* sender) {
        int tag = sender->getTag();
        if (tag == 0) m_selectedCategory = "all";
        else if (tag == 1) m_selectedCategory = "video";
        else if (tag == 2) m_selectedCategory = "news";
        rebuildFilterButtons();
        populateGrid();
    }

    void onSelectLang(CCObject* sender) {
        int tag = sender->getTag();
        if (tag == 0) m_selectedLang = "all";
        else if (tag == 1) m_selectedLang = "es";
        else if (tag == 2) m_selectedLang = "en";
        rebuildFilterButtons();
        populateGrid();
    }

    void onResetChannelFilter(CCObject*) {
        m_filterAccountID = 0;
        populateGrid();
    }

    void onOpenMySamsungProfile(CCObject*) {
        auto am = GJAccountManager::sharedState();
        int myID = am->m_accountID;
        std::string myName = am->m_username.empty() ? "Mi Cuenta GD" : std::string(am->m_username);

        auto popup = SamsungProfilePopup::create(
            myID, myName, m_channels, m_allVideos,
            [this](int filterID) {
                m_filterAccountID = filterID;
                this->populateGrid();
            }
        );
        if (popup) popup->show();
    }

    void fetchVideos() {
        m_statusLabel->setVisible(true);
        m_statusLabel->setString("Cargando videos de GeoTube...");

        auto req = web::WebRequest();
        m_dbListener.bind([this](web::WebTask::Event* e) {
            if (web::WebResponse* res = e->getValue()) {
                if (!res->ok()) {
                    m_statusLabel->setString("Error al conectar con GitHub.");
                    return;
                }
                auto jsonStr = res->string().unwrapOr("");
                auto parsed = matjson::parse(jsonStr);
                if (!parsed) {
                    m_statusLabel->setString("Error al leer videos.json.");
                    return;
                }

                auto root = parsed.unwrap();
                m_channels.clear();
                m_allVideos.clear();

                // Parse Channels
                if (root.contains("channels") && root["channels"].isObject()) {
                    for (auto const& [key, val] : root["channels"]) {
                        GeoChannel ch;
                        ch.author = val["author"].asString().unwrapOr("Creador");
                        ch.ytHandle = val["ytHandle"].asString().unwrapOr("");
                        ch.gdAccount = val["gdAccount"].asString().unwrapOr("");
                        ch.gdAccountID = static_cast<int>(val["gdAccountID"].asInt().unwrapOr(0));
                        ch.avatar = val["avatar"].asString().unwrapOr("");
                        ch.banner = val["banner"].asString().unwrapOr("");
                        if (ch.gdAccountID != 0) {
                            m_channels[ch.gdAccountID] = ch;
                        }
                    }
                }

                // Parse Items
                if (root.contains("items") && root["items"].isArray()) {
                    for (auto const& item : root["items"].asArray().unwrap()) {
                        GeoVideo v;
                        v.id = item["id"].asString().unwrapOr("");
                        v.title = item["title"].asString().unwrapOr("Sin titulo");
                        v.gdAccountID = static_cast<int>(item["gdAccountID"].asInt().unwrapOr(0));
                        v.category = item["category"].asString().unwrapOr("video");
                        v.lang = item["lang"].asString().unwrapOr("es");
                        v.source = item["source"].asString().unwrapOr("official");
                        v.hype = static_cast<int>(item["hype"].asInt().unwrapOr(0));
                        if (!v.id.empty()) {
                            m_allVideos.push_back(v);
                        }
                    }
                }

                // Sort: Community reviewed videos FIRST, then Official
                std::stable_sort(m_allVideos.begin(), m_allVideos.end(), [](GeoVideo const& a, GeoVideo const& b) {
                    bool aComm = (a.source == "community");
                    bool bComm = (b.source == "community");
                    return aComm && !bComm;
                });

                populateGrid();
            }
        });
        m_dbListener.setFilter(req.get(DATABASE_URL));
    }

    void loadThumbnailAsync(std::string const& videoID, CCNode* container, CCSize targetSize) {
        std::string thumbUrl = fmt::format("https://img.youtube.com/vi/{}/mqdefault.jpg", videoID);
        auto listener = std::make_shared<EventListener<web::WebTask>>();
        m_thumbListeners.push_back(listener);

        auto req = web::WebRequest();
        listener->bind([container, targetSize](web::WebTask::Event* e) {
            if (web::WebResponse* res = e->getValue()) {
                if (!res->ok()) return;
                auto bytes = res->data();
                if (bytes.empty()) return;

                auto img = new CCImage();
                if (img->initWithImageData(const_cast<uint8_t*>(bytes.data()), bytes.size())) {
                    auto tex = new CCTexture2D();
                    if (tex->initWithImage(img)) {
                        auto spr = CCSprite::createWithTexture(tex);
                        if (spr) {
                            float sx = targetSize.width / spr->getContentSize().width;
                            float sy = targetSize.height / spr->getContentSize().height;
                            spr->setScaleX(sx);
                            spr->setScaleY(sy);
                            spr->setPosition(targetSize / 2);
                            container->addChild(spr, 2);
                        }
                        tex->release();
                    }
                }
                img->release();
            }
        });
        listener->setFilter(req.get(thumbUrl));
    }

    void populateGrid() {
        auto content = m_scrollLayer->m_contentLayer;
        content->removeAllChildren();
        m_thumbListeners.clear();

        std::vector<GeoVideo> filtered;
        for (auto const& v : m_allVideos) {
            if (m_selectedCategory != "all" && v.category != m_selectedCategory) continue;
            if (m_selectedLang != "all" && v.lang != m_selectedLang) continue;
            if (m_filterAccountID != 0 && v.gdAccountID != m_filterAccountID) continue;
            filtered.push_back(v);
        }

        if (filtered.empty()) {
            m_statusLabel->setVisible(true);
            m_statusLabel->setString("No hay videos en esta categoria todavia.");
            content->setContentSize(m_scrollLayer->getContentSize());
            return;
        }
        m_statusLabel->setVisible(false);

        auto scrollSize = m_scrollLayer->getContentSize();
        int cols = 3;
        float padX = 14.f;
        float padY = 14.f;
        float cardW = (scrollSize.width - padX * (cols + 1)) / cols;
        float thumbH = cardW * (9.f / 16.f);
        float cardH = thumbH + 46.f;

        int rows = (static_cast<int>(filtered.size()) + cols - 1) / cols;
        float totalH = std::max(scrollSize.height, rows * (cardH + padY) + padY);
        content->setContentSize({scrollSize.width, totalH});

        auto gridMenu = CCMenu::create();
        gridMenu->setPosition({0.f, 0.f});
        content->addChild(gridMenu, 5);

        for (size_t i = 0; i < filtered.size(); ++i) {
            auto const& vid = filtered[i];
            int r = static_cast<int>(i) / cols;
            int c = static_cast<int>(i) % cols;

            float x = padX + cardW / 2 + c * (cardW + padX);
            float y = totalH - padY - cardH / 2 - r * (cardH + padY);

            // Samsung Dark Card (#16161B)
            auto card = createCard({cardW, cardH}, {22, 22, 27}, 255);
            card->setPosition({x, y});
            content->addChild(card, 1);

            // Thumbnail Container
            auto thumbBox = createCard({cardW - 8.f, thumbH - 4.f}, {32, 32, 38}, 255);
            thumbBox->setPosition({cardW / 2, cardH - thumbH / 2 - 4.f});
            card->addChild(thumbBox, 2);

            auto playHint = CCLabelBMFont::create("YouTube", "chatFont.fnt");
            playHint->setScale(0.6f);
            playHint->setColor({110, 110, 120});
            playHint->setPosition(thumbBox->getContentSize() / 2);
            thumbBox->addChild(playHint, 1);

            loadThumbnailAsync(vid.id, thumbBox, thumbBox->getContentSize());

            // Invisible clickable overlay over Thumbnail to open video
            auto openArea = CCNode::create();
            openArea->setContentSize(thumbBox->getContentSize());
            auto openBtn = CCMenuItemSpriteExtra::create(
                openArea, this, menu_selector(GeoTubeLayer::onOpenVideo)
            );
            openBtn->setUserObject("video_id", CCString::create(vid.id));
            openBtn->setPosition({x, y + (cardH - thumbH) / 2 - 2.f});
            gridMenu->addChild(openBtn);

            // Title (trimmed cleanly)
            std::string shortTitle = vid.title;
            if (shortTitle.size() > 38) shortTitle = shortTitle.substr(0, 35) + "...";

            auto titleLbl = CCLabelBMFont::create(shortTitle.c_str(), "chatFont.fnt");
            titleLbl->setAnchorPoint({0.f, 0.5f});
            titleLbl->setScale(0.64f);
            titleLbl->setColor({245, 245, 250});
            titleLbl->setPosition({8.f, 30.f});
            card->addChild(titleLbl, 3);

            // Author + Badge (Community vs Official + Lang)
            std::string authorName = m_channels.count(vid.gdAccountID)
                ? m_channels[vid.gdAccountID].author
                : "Comunidad GD";

            std::string badge = (vid.source == "community") ? "[Comunidad]" : "[Oficial]";
            std::string metaStr = fmt::format("{}  {} ({})", authorName, badge, vid.lang);

            auto metaLbl = CCLabelBMFont::create(metaStr.c_str(), "chatFont.fnt");
            metaLbl->setAnchorPoint({0.f, 0.5f});
            metaLbl->setScale(0.55f);
            metaLbl->setColor(vid.source == "community" ? ccColor3B{110, 220, 150} : ccColor3B{155, 160, 175});
            metaLbl->setPosition({8.f, 13.f});
            card->addChild(metaLbl, 3);

            // Clickable Creator Profile button on the bottom metadata strip
            if (vid.gdAccountID != 0) {
                auto creatorArea = CCNode::create();
                creatorArea->setContentSize({cardW - 12.f, 20.f});
                auto creatorBtn = CCMenuItemSpriteExtra::create(
                    creatorArea, this, menu_selector(GeoTubeLayer::onOpenCreatorProfile)
                );
                creatorBtn->setTag(vid.gdAccountID);
                creatorBtn->setPosition({x, y - cardH / 2 + 13.f});
                gridMenu->addChild(creatorBtn);
            }
        }

        m_scrollLayer->moveToTop();
    }

    void onOpenVideo(CCObject* sender) {
        auto btn = static_cast<CCMenuItemSpriteExtra*>(sender);
        if (auto idStr = static_cast<CCString*>(btn->getUserObject("video_id"))) {
            std::string url = fmt::format("https://www.youtube.com/watch?v={}", idStr->getCString());
            CCApplication::sharedApplication()->openURL(url.c_str());
        }
    }

    void onOpenCreatorProfile(CCObject* sender) {
        int accID = sender->getTag();
        std::string name = m_channels.count(accID) ? m_channels[accID].author : "Creador GD";
        auto popup = SamsungProfilePopup::create(
            accID, name, m_channels, m_allVideos,
            [this](int filterID) {
                m_filterAccountID = filterID;
                this->populateGrid();
            }
        );
        if (popup) popup->show();
    }

    void onRefresh(CCObject*) {
        fetchVideos();
    }

    void onBack(CCObject*) {
        CCDirector::sharedDirector()->popSceneWithTransition(0.3f, PopTransition::kPopTransitionFade);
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

// Hook into Geometry Dash Main Menu (MenuLayer)
class $modify(GeoTubeMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;

        if (auto bottomMenu = this->getChildByID("bottom-menu")) {
            auto spr = CCSprite::create("logo.png"_spr);
            if (!spr) {
                spr = CircleButtonSprite::createWithSpriteFrameName(
                    "GJ_playBtn2_001.png", 1.f, CircleBaseColor::Pink, CircleBaseSize::MediumAlt
                );
            } else {
                spr->setScale(0.32f);
            }

            auto btn = CCMenuItemSpriteExtra::create(
                spr, this, menu_selector(GeoTubeMenuLayer::onGeoTube)
            );
            btn->setID("geotube-button"_spr);
            bottomMenu->addChild(btn);
            bottomMenu->updateLayout();
        }

        return true;
    }

    void onGeoTube(CCObject*) {
        CCDirector::sharedDirector()->pushScene(
            CCTransitionFade::create(0.3f, GeoTubeLayer::scene())
        );
    }
};
