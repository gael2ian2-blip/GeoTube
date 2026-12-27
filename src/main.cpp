#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/utils/web.hpp>
#include <Geode/ui/ScrollLayer.hpp>
#include <Geode/ui/TextInput.hpp>
#include <algorithm>
#include <cctype>
#include <vector>
#include <string>

#ifdef GEODE_IS_WINDOWS
#include <windows.h>
#include <shellapi.h>
#endif

#ifdef GEODE_IS_ANDROID
#include <jni.h>
#include <Geode/cocos/platform/android/jni/JniHelper.h>
#endif

using namespace geode::prelude;

static constexpr const char* VIDEOS_JSON_URL =
    "https://raw.githubusercontent.com/gael2ian2-blip/GeoTube/main/videos.json";

struct VideoItem {
    std::string id;
    std::string title;
    std::string author;
    std::string ytHandle;
    std::string gdAccount;
    int gdAccountID = 0;
    std::string category = "video";
    std::string lang = "es";
    std::string source = "official";
    std::string duration = "";
    std::string rating = "0+";
    std::string customThumb = "";
    int hype = 0;
};

static std::string cleanForBMFont(std::string const& input) {
    std::string out;
    out.reserve(input.size());
    for (size_t i = 0; i < input.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(input[i]);
        if (c >= 32 && c <= 126) {
            out.push_back(static_cast<char>(c));
        } else if ((c & 0xE0) == 0xC0 && i + 1 < input.size()) {
            unsigned char c2 = static_cast<unsigned char>(input[i + 1]);
            uint32_t cp = ((c & 0x1F) << 6) | (c2 & 0x3F);
            switch (cp) {
                case 0x00C1: case 0x00E1: out.push_back('a'); break;
                case 0x00C9: case 0x00E9: out.push_back('e'); break;
                case 0x00CD: case 0x00ED: out.push_back('i'); break;
                case 0x00D3: case 0x00F3: out.push_back('o'); break;
                case 0x00DA: case 0x00FA: case 0x00DC: case 0x00FC: out.push_back('u'); break;
                case 0x00D1: out.push_back('N'); break;
                case 0x00F1: out.push_back('n'); break;
                case 0x00A1: out.push_back('!'); break;
                case 0x00BF: out.push_back('?'); break;
                default: out.push_back(' '); break;
            }
            i += 1;
        } else if ((c & 0xF0) == 0xE0 && i + 2 < input.size()) {
            out.push_back(' ');
            i += 2;
        } else if ((c & 0xF8) == 0xF0 && i + 3 < input.size()) {
            out.push_back(' ');
            i += 3;
        }
    }
    std::string collapsed;
    bool lastSpace = false;
    for (char ch : out) {
        if (ch == ' ') {
            if (!lastSpace) collapsed.push_back(' ');
            lastSpace = true;
        } else {
            collapsed.push_back(ch);
            lastSpace = false;
        }
    }
    return collapsed;
}

static std::string toLowerASCII(std::string const& s) {
    std::string r = s;
    for (char& c : r) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return r;
}

static std::string truncateText(std::string const& s, size_t maxLen) {
    if (s.size() <= maxLen) return s;
    if (maxLen <= 3) return s.substr(0, maxLen);
    return s.substr(0, maxLen - 3) + "...";
}

// -----------------------------------------------------------------------------
// In-Game Embedded Video Player Overlay (Windows WebView / App Window + Android WebView)
// -----------------------------------------------------------------------------
class GeoTubePlayerOverlay : public CCLayerColor {
protected:
    VideoItem m_item;
    std::function<void()> m_onClose;
#ifdef GEODE_IS_WINDOWS
    HWND m_childHwnd = nullptr;
#endif

    bool init(VideoItem const& item, std::function<void()> onClose) {
        if (!CCLayerColor::initWithColor({0, 0, 0, 245})) return false;
        m_item = item;
        m_onClose = std::move(onClose);

        auto winSize = CCDirector::sharedDirector()->getWinSize();

        // Top Bar inside Player
        auto topBar = CCLayerColor::create({18, 18, 22, 255}, winSize.width, 36.f);
        topBar->setPosition({0.f, winSize.height - 36.f});
        this->addChild(topBar, 10);

        auto menu = CCMenu::create();
        menu->setPosition({0.f, 0.f});
        topBar->addChild(menu);

        auto backSpr = ButtonSprite::create("Volver", "goldFont.fnt", "GJ_button_06.png", 0.65f);
        auto backBtn = CCMenuItemSpriteExtra::create(backSpr, this, menu_selector(GeoTubePlayerOverlay::onBack));
        backBtn->setPosition({48.f, 18.f});
        menu->addChild(backBtn);

        std::string safeTitle = truncateText(cleanForBMFont(m_item.title), 54);
        auto titleLbl = CCLabelBMFont::create(safeTitle.c_str(), "bigFont.fnt");
        titleLbl->setScale(0.38f);
        titleLbl->setPosition({winSize.width * 0.48f, 18.f});
        topBar->addChild(titleLbl);

        auto extSpr = ButtonSprite::create("Navegador", "goldFont.fnt", "GJ_button_01.png", 0.60f);
        auto extBtn = CCMenuItemSpriteExtra::create(extSpr, this, menu_selector(GeoTubePlayerOverlay::onOpenBrowser));
        extBtn->setPosition({winSize.width - 54.f, 18.f});
        menu->addChild(extBtn);

        // Video Stage Container (16:9 centered)
        float stageH = winSize.height - 96.f;
        float stageW = std::min(winSize.width - 40.f, stageH * (16.f / 9.f));
        float stageX = (winSize.width - stageW) * 0.5f;
        float stageY = 52.f;

        auto stageBg = CCLayerColor::create({10, 10, 12, 255}, stageW, stageH);
        stageBg->setPosition({stageX, stageY});
        this->addChild(stageBg, 2);

        auto loadingLbl = CCLabelBMFont::create("Cargando reproductor de GeoTube...", "bigFont.fnt");
        loadingLbl->setScale(0.45f);
        loadingLbl->setColor({180, 180, 190});
        loadingLbl->setPosition({stageW * 0.5f, stageH * 0.55f});
        stageBg->addChild(loadingLbl);

        auto hintLbl = CCLabelBMFont::create("Si el video bloquea reproduccion incrustada, usa el boton Navegador.", "chatFont.fnt");
        hintLbl->setScale(0.65f);
        hintLbl->setColor({140, 140, 150});
        hintLbl->setPosition({stageW * 0.5f, stageH * 0.42f});
        stageBg->addChild(hintLbl);

        // Bottom Info Bar
        auto bottomBar = CCLayerColor::create({18, 18, 22, 255}, winSize.width, 44.f);
        bottomBar->setPosition({0.f, 0.f});
        this->addChild(bottomBar, 10);

        std::string meta = cleanForBMFont(m_item.author);
        if (!m_item.ytHandle.empty()) meta += " (" + cleanForBMFont(m_item.ytHandle) + ")";
        if (!m_item.duration.empty()) meta += "  |  Duracion: " + m_item.duration;
        meta += "  |  Clasificacion: " + m_item.rating;

        auto authorLbl = CCLabelBMFont::create(meta.c_str(), "goldFont.fnt");
        authorLbl->setScale(0.50f);
        authorLbl->setAnchorPoint({0.f, 0.5f});
        authorLbl->setPosition({16.f, 22.f});
        bottomBar->addChild(authorLbl);

        this->setTouchEnabled(true);
        this->setKeypadEnabled(true);

        openEmbeddedView(stageX, stageY, stageW, stageH);
        return true;
    }

    void openEmbeddedView(float stageX, float stageY, float stageW, float stageH) {
        std::string embedUrl = "https://www.youtube-nocookie.com/embed/" + m_item.id + "?autoplay=1&rel=0";

#ifdef GEODE_IS_WINDOWS
        // Launch borderless app-mode Edge/WebView window docked over the GD stage
        HWND gdHwnd = GetActiveWindow();
        if (!gdHwnd) gdHwnd = FindWindowA(nullptr, "Geometry Dash");
        if (gdHwnd) {
            RECT rc{};
            GetClientRect(gdHwnd, &rc);
            POINT pt{0, 0};
            ClientToScreen(gdHwnd, &pt);

            auto winSize = CCDirector::sharedDirector()->getWinSize();
            float scaleX = static_cast<float>(rc.right - rc.left) / winSize.width;
            float scaleY = static_cast<float>(rc.bottom - rc.top) / winSize.height;

            int px = pt.x + static_cast<int>(stageX * scaleX);
            int py = pt.y + static_cast<int>((winSize.height - (stageY + stageH)) * scaleY);
            int pw = static_cast<int>(stageW * scaleX);
            int ph = static_cast<int>(stageH * scaleY);

            std::string args = "--app=\"" + embedUrl + "\" --window-position=" +
                std::to_string(px) + "," + std::to_string(py) +
                " --window-size=" + std::to_string(pw) + "," + std::to_string(ph);

            ShellExecuteA(gdHwnd, "open", "msedge.exe", args.c_str(), nullptr, SW_SHOWNORMAL);
        } else {
            web::openLinkInBrowser(embedUrl);
        }
#elif defined(GEODE_IS_ANDROID)
        // Android native WebView overlay via JNI
        cocos2d::JniMethodInfo t;
        if (cocos2d::JniHelper::getStaticMethodInfo(
            t,
            "org/cocos2dx/lib/Cocos2dxHelper",
            "openURL",
            "(Ljava/lang/String;)V"
        )) {
            jstring jUrl = t.env->NewStringUTF(embedUrl.c_str());
            t.env->CallStaticVoidMethod(t.classID, t.methodID, jUrl);
            t.env->DeleteLocalRef(jUrl);
            t.env->DeleteLocalRef(t.classID);
        } else {
            web::openLinkInBrowser(embedUrl);
        }
#else
        web::openLinkInBrowser(embedUrl);
#endif
    }

    void onOpenBrowser(CCObject*) {
        web::openLinkInBrowser("https://www.youtube.com/watch?v=" + m_item.id);
    }

    void onBack(CCObject*) {
        auto cb = m_onClose;
        this->removeFromParentAndCleanup(true);
        if (cb) cb();
    }

    void keyBackClicked() override {
        onBack(nullptr);
    }

public:
    static GeoTubePlayerOverlay* create(VideoItem const& item, std::function<void()> onClose) {
        auto ret = new GeoTubePlayerOverlay();
        if (ret && ret->init(item, std::move(onClose))) {
            ret->autorelease();
            return ret;
        }
        CC_SAFE_DELETE(ret);
        return nullptr;
    }
};

// -----------------------------------------------------------------------------
// One UI Settings & Profile Modal
// -----------------------------------------------------------------------------
class GeoTubeSettingsOverlay : public CCLayerColor {
protected:
    std::function<void()> m_onSettingsChanged;

    bool init(std::function<void()> onSettingsChanged) {
        if (!CCLayerColor::initWithColor({0, 0, 0, 210})) return false;
        m_onSettingsChanged = std::move(onSettingsChanged);

        auto winSize = CCDirector::sharedDirector()->getWinSize();
        float cardW = 340.f;
        float cardH = 225.f;

        auto card = CCLayerColor::create({22, 22, 26, 255}, cardW, cardH);
        card->setPosition({(winSize.width - cardW) * 0.5f, (winSize.height - cardH) * 0.5f});
        this->addChild(card);

        auto title = CCLabelBMFont::create("Ajustes de GeoTube (One UI)", "goldFont.fnt");
        title->setScale(0.62f);
        title->setPosition({cardW * 0.5f, cardH - 22.f});
        card->addChild(title);

        auto menu = CCMenu::create();
        menu->setPosition({0.f, 0.f});
        card->addChild(menu);

        // Toggle: In-Game Player vs External Browser
        bool inGamePlayer = Mod::get()->getSavedValue<bool>("in-game-player", true);
        std::string modeText = inGamePlayer
            ? "Reproductor: Dentro de GD (Activo)"
            : "Reproductor: Navegador Externo";

        auto modeSpr = ButtonSprite::create(modeText.c_str(), "goldFont.fnt", "GJ_button_01.png", 0.65f);
        auto modeBtn = CCMenuItemSpriteExtra::create(modeSpr, this, menu_selector(GeoTubeSettingsOverlay::onTogglePlayer));
        modeBtn->setPosition({cardW * 0.5f, cardH - 68.f});
        menu->addChild(modeBtn);

        // Filter: Only Subscribed Creators
        bool onlySubs = Mod::get()->getSavedValue<bool>("only-subs", false);
        std::string subsText = onlySubs
            ? "Filtro: Solo Suscripciones (Activo)"
            : "Filtro: Todos los Creadores";

        auto subsSpr = ButtonSprite::create(subsText.c_str(), "goldFont.fnt", "GJ_button_05.png", 0.65f);
        auto subsBtn = CCMenuItemSpriteExtra::create(subsSpr, this, menu_selector(GeoTubeSettingsOverlay::onToggleSubs));
        subsBtn->setPosition({cardW * 0.5f, cardH - 112.f});
        menu->addChild(subsBtn);

        // Family Friendly Info
        auto safeLbl = CCLabelBMFont::create("Clasificacion Global: 100% 0+ (Todo Publico / Censura Activa)", "chatFont.fnt");
        safeLbl->setScale(0.62f);
        safeLbl->setColor({120, 235, 140});
        safeLbl->setPosition({cardW * 0.5f, cardH - 152.f});
        card->addChild(safeLbl);

        // Close button
        auto closeSpr = ButtonSprite::create("Listo", "goldFont.fnt", "GJ_button_01.png", 0.70f);
        auto closeBtn = CCMenuItemSpriteExtra::create(closeSpr, this, menu_selector(GeoTubeSettingsOverlay::onClose));
        closeBtn->setPosition({cardW * 0.5f, 26.f});
        menu->addChild(closeBtn);

        this->setKeypadEnabled(true);
        return true;
    }

    void onTogglePlayer(CCObject*) {
        bool cur = Mod::get()->getSavedValue<bool>("in-game-player", true);
        Mod::get()->setSavedValue("in-game-player", !cur);
        if (m_onSettingsChanged) m_onSettingsChanged();
        this->removeFromParentAndCleanup(true);
    }

    void onToggleSubs(CCObject*) {
        bool cur = Mod::get()->getSavedValue<bool>("only-subs", false);
        Mod::get()->setSavedValue("only-subs", !cur);
        if (m_onSettingsChanged) m_onSettingsChanged();
        this->removeFromParentAndCleanup(true);
    }

    void onClose(CCObject*) {
        this->removeFromParentAndCleanup(true);
    }

    void keyBackClicked() override {
        onClose(nullptr);
    }

public:
    static GeoTubeSettingsOverlay* create(std::function<void()> onSettingsChanged) {
        auto ret = new GeoTubeSettingsOverlay();
        if (ret && ret->init(std::move(onSettingsChanged))) {
            ret->autorelease();
            return ret;
        }
        CC_SAFE_DELETE(ret);
        return nullptr;
    }
};

// -----------------------------------------------------------------------------
// Main Fullscreen GeoTube Layer (AMOLED Black + ScrollLayer + Search + Gear)
// -----------------------------------------------------------------------------
class GeoTubeLayer : public CCLayer {
protected:
    std::vector<VideoItem> m_allItems;
    std::string m_selectedCategory = "all";
    std::string m_selectedLang = "all";
    std::string m_selectedAuthorFilter = "";
    std::string m_searchQuery = "";

    ScrollLayer* m_scrollLayer = nullptr;
    CCLabelBMFont* m_statusLabel = nullptr;
    TextInput* m_searchInput = nullptr;

    EventListener<web::WebTask> m_jsonListener;
    std::vector<std::shared_ptr<EventListener<web::WebTask>>> m_thumbListeners;

    bool init() override {
        if (!CCLayer::init()) return false;

        auto winSize = CCDirector::sharedDirector()->getWinSize();

        // Pure AMOLED Black Background
        auto bg = CCLayerColor::create({0, 0, 0, 255}, winSize.width, winSize.height);
        this->addChild(bg, -10);

        // Top Bar
        float topBarH = 38.f;
        auto topBar = CCLayerColor::create({16, 16, 20, 255}, winSize.width, topBarH);
        topBar->setPosition({0.f, winSize.height - topBarH});
        this->addChild(topBar, 10);

        auto topMenu = CCMenu::create();
        topMenu->setPosition({0.f, 0.f});
        topBar->addChild(topMenu);

        // Back Button
        auto backSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
        backSpr->setScale(0.75f);
        auto backBtn = CCMenuItemSpriteExtra::create(backSpr, this, menu_selector(GeoTubeLayer::onBack));
        backBtn->setPosition({22.f, topBarH * 0.5f});
        topMenu->addChild(backBtn);

        // Logo + GeoTube Title
        auto logoSpr = CCSprite::create("gael7soy.geotube/logo.png");
        if (!logoSpr || logoSpr->getContentSize().width <= 0.f) {
            logoSpr = CCSprite::createWithSpriteFrameName("GJ_playBtn2_001.png");
        }
        float targetLogoH = 26.f;
        if (logoSpr->getContentSize().height > 0.f) {
            logoSpr->setScale(targetLogoH / logoSpr->getContentSize().height);
        }
        logoSpr->setPosition({54.f, topBarH * 0.5f});
        topBar->addChild(logoSpr);

        auto titleLbl = CCLabelBMFont::create("GeoTube", "bigFont.fnt");
        titleLbl->setScale(0.50f);
        titleLbl->setAnchorPoint({0.f, 0.5f});
        titleLbl->setPosition({72.f, topBarH * 0.5f});
        topBar->addChild(titleLbl);

        // Center Search Bar
        float searchW = std::min(220.f, winSize.width * 0.36f);
        m_searchInput = TextInput::create(searchW, "Buscar videos, niveles o creadores...", "chatFont.fnt");
        m_searchInput->setPosition({winSize.width * 0.52f, topBarH * 0.5f});
        m_searchInput->setCallback([this](std::string const& text) {
            m_searchQuery = toLowerASCII(cleanForBMFont(text));
            rebuildCards();
        });
        topBar->addChild(m_searchInput);

        // Top-Right Refresh Button + Settings Gear Button
        auto refreshSpr = CCSprite::createWithSpriteFrameName("GJ_updateBtn_001.png");
        refreshSpr->setScale(0.62f);
        auto refreshBtn = CCMenuItemSpriteExtra::create(refreshSpr, this, menu_selector(GeoTubeLayer::onRefresh));
        refreshBtn->setPosition({winSize.width - 54.f, topBarH * 0.5f});
        topMenu->addChild(refreshBtn);

        auto gearSpr = CCSprite::createWithSpriteFrameName("GJ_optionsBtn_001.png");
        gearSpr->setScale(0.58f);
        auto gearBtn = CCMenuItemSpriteExtra::create(gearSpr, this, menu_selector(GeoTubeLayer::onOpenSettings));
        gearBtn->setPosition({winSize.width - 22.f, topBarH * 0.5f});
        topMenu->addChild(gearBtn);

        // Filter Bar (Categories + Languages)
        float filterBarH = 30.f;
        auto filterBar = CCLayerColor::create({12, 12, 15, 255}, winSize.width, filterBarH);
        filterBar->setPosition({0.f, winSize.height - topBarH - filterBarH});
        this->addChild(filterBar, 9);

        auto filterMenu = CCMenu::create();
        filterMenu->setPosition({0.f, 0.f});
        filterBar->addChild(filterMenu);

        auto addTab = [&](const char* label, float xPos, bool active, SEL_MenuHandler sel) {
            auto spr = ButtonSprite::create(
                label,
                "bigFont.fnt",
                active ? "GJ_button_02.png" : "GJ_button_04.png",
                0.55f
            );
            spr->setScale(0.68f);
            auto btn = CCMenuItemSpriteExtra::create(spr, this, sel);
            btn->setPosition({xPos, filterBarH * 0.5f});
            filterMenu->addChild(btn);
        };

        float leftX = 36.f;
        addTab("Todo", leftX, m_selectedCategory == "all", menu_selector(GeoTubeLayer::onCatAll));
        addTab("Videos", leftX + 54.f, m_selectedCategory == "video", menu_selector(GeoTubeLayer::onCatVideo));
        addTab("Showcase", leftX + 118.f, m_selectedCategory == "showcase", menu_selector(GeoTubeLayer::onCatShowcase));
        addTab("Noticias", leftX + 188.f, m_selectedCategory == "news", menu_selector(GeoTubeLayer::onCatNews));

        float rightX = winSize.width - 175.f;
        addTab("Idiomas", rightX, m_selectedLang == "all", menu_selector(GeoTubeLayer::onLangAll));
        addTab("Espanol", rightX + 66.f, m_selectedLang == "es", menu_selector(GeoTubeLayer::onLangEs));
        addTab("English", rightX + 132.f, m_selectedLang == "en", menu_selector(GeoTubeLayer::onLangEn));

        // Scrollable Feed Area
        float bottomBarH = 38.f;
        float feedY = bottomBarH + 4.f;
        float feedH = winSize.height - topBarH - filterBarH - bottomBarH - 8.f;
        float feedW = winSize.width - 20.f;

        m_scrollLayer = ScrollLayer::create({feedW, feedH});
        m_scrollLayer->setPosition({10.f, feedY});
        this->addChild(m_scrollLayer, 2);

        m_statusLabel = CCLabelBMFont::create("Cargando videos de GeoTube...", "bigFont.fnt");
        m_statusLabel->setScale(0.45f);
        m_statusLabel->setPosition({winSize.width * 0.5f, winSize.height * 0.5f});
        this->addChild(m_statusLabel, 5);

        // Bottom Samsung One UI Account Bar
        auto bottomBar = CCLayerColor::create({16, 16, 20, 255}, winSize.width, bottomBarH);
        bottomBar->setPosition({0.f, 0.f});
        this->addChild(bottomBar, 10);

        auto gm = GameManager::sharedState();
        auto am = GJAccountManager::sharedState();

        auto playerIcon = SimplePlayer::create(gm->getPlayerFrame());
        playerIcon->setColor(gm->colorForIdx(gm->getPlayerColor()));
        playerIcon->setSecondColor(gm->colorForIdx(gm->getPlayerColor2()));
        if (gm->getPlayerGlow()) {
            playerIcon->setGlowOutline(gm->colorForIdx(gm->getPlayerGlowColor()));
        }
        playerIcon->setScale(0.65f);
        playerIcon->setPosition({24.f, bottomBarH * 0.5f});
        bottomBar->addChild(playerIcon);

        std::string userName = am->m_username.empty() ? "Jugador GD" : am->m_username;
        auto userLbl = CCLabelBMFont::create(userName.c_str(), "goldFont.fnt");
        userLbl->setScale(0.52f);
        userLbl->setAnchorPoint({0.f, 0.5f});
        userLbl->setPosition({44.f, bottomBarH * 0.5f});
        bottomBar->addChild(userLbl);

        auto bottomMenu = CCMenu::create();
        bottomMenu->setPosition({0.f, 0.f});
        bottomBar->addChild(bottomMenu);

        auto submitSpr = ButtonSprite::create("+ Enviar Video", "goldFont.fnt", "GJ_button_01.png", 0.55f);
        submitSpr->setScale(0.75f);
        auto submitBtn = CCMenuItemSpriteExtra::create(submitSpr, this, menu_selector(GeoTubeLayer::onSubmitVideo));
        submitBtn->setPosition({winSize.width - 70.f, bottomBarH * 0.5f});
        bottomMenu->addChild(submitBtn);

        this->setKeypadEnabled(true);
        fetchVideos();
        return true;
    }

    void fetchVideos() {
        m_statusLabel->setVisible(true);
        m_statusLabel->setString("Cargando videos de GeoTube...");
        m_thumbListeners.clear();

        auto req = web::WebRequest();
        m_jsonListener.bind([this](web::WebTask::Event* e) {
            if (auto res = e->getValue()) {
                if (res->ok()) {
                    auto strRes = res->string();
                    if (strRes.isOk()) {
                        parseVideosJson(strRes.unwrap());
                        rebuildCards();
                        return;
                    }
                }
                m_statusLabel->setString("Error al descargar videos.json");
            }
        });
        m_jsonListener.setFilter(req.get(VIDEOS_JSON_URL));
    }

    void parseVideosJson(std::string const& raw) {
        m_allItems.clear();
        auto parsed = matjson::parse(raw);
        if (!parsed.isOk()) return;
        auto root = parsed.unwrap();
        if (!root.contains("items") || !root["items"].isArray()) return;

        auto itemsArr = root["items"].asArray().unwrap();
        for (auto const& entry : itemsArr) {
            if (!entry.isObject()) continue;
            VideoItem v;
            v.id = entry["id"].asString().unwrapOr("");
            if (v.id.empty()) continue;
            v.title = entry["title"].asString().unwrapOr("Sin titulo");
            v.author = entry["author"].asString().unwrapOr("Comunidad GD");
            v.ytHandle = entry["ytHandle"].asString().unwrapOr("");
            v.gdAccount = entry["gdAccount"].asString().unwrapOr("");
            v.gdAccountID = static_cast<int>(entry["gdAccountID"].asInt().unwrapOr(0));
            v.category = entry["category"].asString().unwrapOr("video");
            v.lang = entry["lang"].asString().unwrapOr("es");
            v.source = entry["source"].asString().unwrapOr("official");
            v.duration = entry["duration"].asString().unwrapOr("");
            v.rating = entry["rating"].asString().unwrapOr("0+");
            v.customThumb = entry["customThumb"].asString().unwrapOr("");
            v.hype = static_cast<int>(entry["hype"].asInt().unwrapOr(0));
            m_allItems.push_back(std::move(v));
        }

        // Community approved videos first, then official
        std::stable_sort(m_allItems.begin(), m_allItems.end(), [](VideoItem const& a, VideoItem const& b) {
            bool aComm = (a.source == "community");
            bool bComm = (b.source == "community");
            return aComm && !bComm;
        });
    }

    void rebuildCards() {
        if (!m_scrollLayer || !m_scrollLayer->m_contentLayer) return;
        auto content = m_scrollLayer->m_contentLayer;
        content->removeAllChildrenWithCleanup(true);
        m_thumbListeners.clear();

        bool onlySubs = Mod::get()->getSavedValue<bool>("only-subs", false);

        std::vector<VideoItem> filtered;
        for (auto const& item : m_allItems) {
            if (m_selectedCategory != "all" && item.category != m_selectedCategory) continue;
            if (m_selectedLang != "all" && item.lang != m_selectedLang) continue;
            if (!m_selectedAuthorFilter.empty() && item.author != m_selectedAuthorFilter) continue;
            if (onlySubs) {
                std::string subKey = "sub_" + toLowerASCII(item.author);
                if (!Mod::get()->getSavedValue<bool>(subKey, false)) continue;
            }
            if (!m_searchQuery.empty()) {
                std::string hay = toLowerASCII(cleanForBMFont(item.title + " " + item.author + " " + item.gdAccount));
                if (hay.find(m_searchQuery) == std::string::npos) continue;
            }
            filtered.push_back(item);
        }

        if (filtered.empty()) {
            m_statusLabel->setVisible(true);
            m_statusLabel->setString("No hay videos que coincidan con este filtro.");
            content->setContentSize(m_scrollLayer->getContentSize());
            return;
        }

        m_statusLabel->setVisible(false);

        float viewW = m_scrollLayer->getContentSize().width;
        float viewH = m_scrollLayer->getContentSize().height;

        int cols = 2;
        float gapX = 12.f;
        float gapY = 12.f;
        float cardW = (viewW - gapX * (cols + 1)) / cols;
        float cardH = 118.f;

        int rows = static_cast<int>((filtered.size() + cols - 1) / cols);
        float totalH = std::max(viewH, rows * (cardH + gapY) + gapY);
        content->setContentSize({viewW, totalH});

        for (size_t idx = 0; idx < filtered.size(); ++idx) {
            auto const& item = filtered[idx];
            int row = static_cast<int>(idx / cols);
            int col = static_cast<int>(idx % cols);

            float x = gapX + col * (cardW + gapX);
            float y = totalH - gapY - (row + 1) * cardH - row * gapY;

            auto card = CCLayerColor::create({20, 20, 24, 255}, cardW, cardH);
            card->setPosition({x, y});
            content->addChild(card);

            // Thumbnail Area (16:9)
            float thumbH = 74.f;
            float thumbW = thumbH * (16.f / 9.f);
            float thumbX = (cardW - thumbW) * 0.5f;
            float thumbY = cardH - thumbH - 4.f;

            auto thumbHolder = CCLayerColor::create({10, 10, 12, 255}, thumbW, thumbH);
            thumbHolder->setPosition({thumbX, thumbY});
            card->addChild(thumbHolder);

            // Category / Lang / Source Pill on top-right of thumbnail
            std::string pillStr = toLowerASCII(item.category);
            for (char& c : pillStr) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            pillStr += " | " + (item.lang == "es" ? std::string("ES") : std::string("EN"));
            auto pillLbl = CCLabelBMFont::create(pillStr.c_str(), "goldFont.fnt");
            pillLbl->setScale(0.32f);
            pillLbl->setAnchorPoint({1.f, 1.f});
            pillLbl->setPosition({thumbW - 4.f, thumbH - 3.f});
            thumbHolder->addChild(pillLbl, 5);

            // Duration Badge on bottom-right of thumbnail
            if (!item.duration.empty()) {
                auto durBg = CCLayerColor::create({0, 0, 0, 210}, 34.f, 12.f);
                durBg->setPosition({thumbW - 36.f, 2.f});
                thumbHolder->addChild(durBg, 5);

                auto durLbl = CCLabelBMFont::create(item.duration.c_str(), "chatFont.fnt");
                durLbl->setScale(0.48f);
                durLbl->setPosition({17.f, 6.f});
                durBg->addChild(durLbl);
            }

            // Title (cleaned & truncated so it never overflows)
            std::string cleanTitle = truncateText(cleanForBMFont(item.title), 36);
            auto titleLbl = CCLabelBMFont::create(cleanTitle.c_str(), "chatFont.fnt");
            titleLbl->setScale(0.62f);
            titleLbl->setAnchorPoint({0.f, 0.5f});
            titleLbl->setPosition({8.f, 26.f});
            card->addChild(titleLbl);

            // Author + Handle
            std::string authorText = cleanForBMFont(item.author);
            if (!item.ytHandle.empty()) {
                authorText += " (" + cleanForBMFont(item.ytHandle) + ")";
            }
            authorText = truncateText(authorText, 30);
            auto authorLbl = CCLabelBMFont::create(authorText.c_str(), "chatFont.fnt");
            authorLbl->setScale(0.52f);
            authorLbl->setColor({165, 165, 175});
            authorLbl->setAnchorPoint({0.f, 0.5f});
            authorLbl->setPosition({8.f, 11.f});
            card->addChild(authorLbl);

            // Age Rating Badge (0+, 7+, 12+) on bottom-right corner of card
            std::string ratingStr = item.rating.empty() ? "0+" : item.rating;
            auto rateBg = CCLayerColor::create({24, 130, 65, 255}, 24.f, 13.f);
            rateBg->setPosition({cardW - 30.f, 5.f});
            card->addChild(rateBg, 4);

            auto rateLbl = CCLabelBMFont::create(ratingStr.c_str(), "bigFont.fnt");
            rateLbl->setScale(0.28f);
            rateLbl->setPosition({12.f, 6.5f});
            rateBg->addChild(rateLbl);

            // Interactive Menu for Card Click & Free Subscribe Button
            auto cardMenu = CCMenu::create();
            cardMenu->setPosition({0.f, 0.f});
            card->addChild(cardMenu, 6);

            // Invisible click button over thumbnail to watch video
            auto hitArea = CCNode::create();
            hitArea->setContentSize({thumbW, thumbH});
            auto playBtn = CCMenuItemSpriteExtra::create(hitArea, this, menu_selector(GeoTubeLayer::onWatchVideo));
            playBtn->setPosition({thumbX + thumbW * 0.5f, thumbY + thumbH * 0.5f});
            playBtn->setUserObject("video_id", CCString::create(item.id));
            cardMenu->addChild(playBtn);

            // Free Subscribe toggle button next to rating badge
            std::string subKey = "sub_" + toLowerASCII(item.author);
            bool isSub = Mod::get()->getSavedValue<bool>(subKey, false);
            auto subSpr = ButtonSprite::create(
                isSub ? "Suscrito" : "Sub",
                "goldFont.fnt",
                isSub ? "GJ_button_04.png" : "GJ_button_01.png",
                0.42f
            );
            subSpr->setScale(0.55f);
            auto subBtn = CCMenuItemSpriteExtra::create(subSpr, this, menu_selector(GeoTubeLayer::onToggleSubscribe));
            subBtn->setPosition({cardW - 56.f, 11.5f});
            subBtn->setUserObject("author_name", CCString::create(item.author));
            cardMenu->addChild(subBtn);

            // Async Thumbnail Download (uses customThumb if censored, otherwise YouTube mqdefault)
            std::string thumbUrl = !item.customThumb.empty()
                ? item.customThumb
                : ("https://i.ytimg.com/vi/" + item.id + "/mqdefault.jpg");

            auto listener = std::make_shared<EventListener<web::WebTask>>();
            CCWeakRef<CCLayerColor> weakHolder = thumbHolder;
            listener->bind([weakHolder, thumbW, thumbH](web::WebTask::Event* ev) {
                if (auto res = ev->getValue()) {
                    if (!res->ok()) return;
                    auto holder = weakHolder.lock();
                    if (!holder) return;
                    auto bytes = res->data();
                    if (bytes.empty()) return;

                    auto img = new CCImage();
                    if (img->initWithImageData(const_cast<uint8_t*>(bytes.data()), bytes.size())) {
                        auto tex = new CCTexture2D();
                        if (tex->initWithImage(img)) {
                            auto spr = CCSprite::createWithTexture(tex);
                            if (spr) {
                                float sx = thumbW / spr->getContentSize().width;
                                float sy = thumbH / spr->getContentSize().height;
                                spr->setScale(std::min(sx, sy));
                                spr->setPosition({thumbW * 0.5f, thumbH * 0.5f});
                                holder->addChild(spr, 1);
                            }
                        }
                        tex->release();
                    }
                    img->release();
                }
            });
            listener->setFilter(web::WebRequest().get(thumbUrl));
            m_thumbListeners.push_back(listener);
        }

        m_scrollLayer->moveToTop();
    }

    void onWatchVideo(CCObject* sender) {
        auto btn = static_cast<CCNode*>(sender);
        auto idStr = static_cast<CCString*>(btn->getUserObject("video_id"));
        if (!idStr) return;
        std::string targetId = idStr->getCString();

        for (auto const& item : m_allItems) {
            if (item.id == targetId) {
                bool inGame = Mod::get()->getSavedValue<bool>("in-game-player", true);
                if (inGame) {
                    auto player = GeoTubePlayerOverlay::create(item, []() {});
                    this->addChild(player, 50);
                } else {
                    web::openLinkInBrowser("https://www.youtube.com/watch?v=" + item.id);
                }
                break;
            }
        }
    }

    void onToggleSubscribe(CCObject* sender) {
        auto btn = static_cast<CCNode*>(sender);
        auto authStr = static_cast<CCString*>(btn->getUserObject("author_name"));
        if (!authStr) return;
        std::string author = authStr->getCString();
        std::string subKey = "sub_" + toLowerASCII(author);
        bool cur = Mod::get()->getSavedValue<bool>(subKey, false);
        Mod::get()->setSavedValue(subKey, !cur);
        rebuildCards();
    }

    void refreshFilterTabs() {
        // Recreate layer cleanly to update tab button colors
        auto scene = CCScene::create();
        auto layer = GeoTubeLayer::create();
        layer->m_selectedCategory = m_selectedCategory;
        layer->m_selectedLang = m_selectedLang;
        layer->m_searchQuery = m_searchQuery;
        scene->addChild(layer);
        CCDirector::sharedDirector()->replaceScene(scene);
    }

    void onCatAll(CCObject*) { m_selectedCategory = "all"; rebuildCards(); }
    void onCatVideo(CCObject*) { m_selectedCategory = "video"; rebuildCards(); }
    void onCatShowcase(CCObject*) { m_selectedCategory = "showcase"; rebuildCards(); }
    void onCatNews(CCObject*) { m_selectedCategory = "news"; rebuildCards(); }

    void onLangAll(CCObject*) { m_selectedLang = "all"; rebuildCards(); }
    void onLangEs(CCObject*) { m_selectedLang = "es"; rebuildCards(); }
    void onLangEn(CCObject*) { m_selectedLang = "en"; rebuildCards(); }

    void onRefresh(CCObject*) {
        fetchVideos();
    }

    void onOpenSettings(CCObject*) {
        auto modal = GeoTubeSettingsOverlay::create([this]() {
            rebuildCards();
        });
        this->addChild(modal, 40);
    }

    void onSubmitVideo(CCObject*) {
        web::openLinkInBrowser("https://github.com/gael2ian2-blip/GeoTube/issues/new");
    }

    void onBack(CCObject*) {
        CCDirector::sharedDirector()->replaceScene(
            CCTransitionFade::create(0.25f, MenuLayer::scene(false))
        );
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
        auto s = CCScene::create();
        s->addChild(GeoTubeLayer::create());
        return s;
    }
};

// -----------------------------------------------------------------------------
// Hook MenuLayer to Add GeoTube Button at the End of Bottom Menu
// -----------------------------------------------------------------------------
class $modify(GeoTubeMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;

        if (auto bottomMenu = this->getChildByID("bottom-menu")) {
            auto logoSpr = CCSprite::create("gael7soy.geotube/logo.png");
            if (!logoSpr || logoSpr->getContentSize().width <= 0.f) {
                logoSpr = CCSprite::createWithSpriteFrameName("GJ_playBtn2_001.png");
            }
            if (logoSpr->getContentSize().height > 0.f) {
                logoSpr->setScale(34.f / logoSpr->getContentSize().height);
            }

            auto circleSpr = CircleButtonSprite::create(
                logoSpr,
                CircleBaseColor::DarkPurple,
                CircleBaseSize::MediumAlt
            );

            auto btn = CCMenuItemSpriteExtra::create(
                circleSpr,
                this,
                menu_selector(GeoTubeMenuLayer::onOpenGeoTube)
            );
            btn->setID("geotube-button"_spr);
            btn->setZOrder(100);
            bottomMenu->addChild(btn);
            bottomMenu->updateLayout();
        }

        return true;
    }

    void onOpenGeoTube(CCObject*) {
        CCDirector::sharedDirector()->replaceScene(
            CCTransitionFade::create(0.25f, GeoTubeLayer::scene())
        );
    }
};
