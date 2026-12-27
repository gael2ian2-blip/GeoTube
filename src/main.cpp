#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/utils/web.hpp>
#include <Geode/ui/GeodeUI.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/ui/ScrollLayer.hpp>
#include <Geode/loader/Event.hpp>

#ifdef GEODE_IS_WINDOWS
#include <windows.h>
#include <shellapi.h>
#endif

using namespace geode::prelude;

struct ThemePalette {
    ccColor4B bg;
    ccColor4B bar;
    ccColor4B card;
    ccColor4B accent;
    ccColor3B textMain;
    ccColor3B textSub;
};

static ThemePalette getThemePalette() {
    std::string theme = Mod::get()->getSettingValue<std::string>("theme-color");
    if (theme == "Blanco") {
        return {{245, 246, 250, 255}, {230, 232, 240, 255}, {255, 255, 255, 255}, {220, 40, 40, 255}, {20, 20, 25}, {90, 95, 110}};
    }
    ccColor4B accent = {255, 50, 50, 255};
    if (theme == "Rojo") accent = {235, 45, 45, 255};
    else if (theme == "Amarillo") accent = {240, 200, 20, 255};
    else if (theme == "Azul") accent = {45, 125, 255, 255};
    else if (theme == "Naranja") accent = {255, 130, 20, 255};
    else if (theme == "Verde") accent = {40, 200, 95, 255};
    else if (theme == "Morado") accent = {155, 70, 245, 255};
    else if (theme == "Bermellon") accent = {245, 75, 45, 255};
    else if (theme == "Ambar") accent = {255, 175, 25, 255};
    else if (theme == "Lima") accent = {155, 225, 45, 255};
    else if (theme == "Turquesa") accent = {30, 210, 195, 255};
    else if (theme == "Indigo") accent = {85, 75, 235, 255};
    else if (theme == "Magenta") accent = {235, 55, 175, 255};
    else if (theme == "Rosa Pastel") accent = {255, 175, 195, 255};
    else if (theme == "Amarillo Pastel") accent = {255, 240, 165, 255};
    else if (theme == "Azul Pastel") accent = {165, 205, 255, 255};
    else if (theme == "Durazno Pastel") accent = {255, 200, 165, 255};
    else if (theme == "Menta Pastel") accent = {165, 245, 205, 255};
    else if (theme == "Lavanda Pastel") accent = {205, 180, 255, 255};
    else if (theme == "Coral Pastel") accent = {255, 180, 170, 255};
    else if (theme == "Crema Pastel") accent = {255, 230, 180, 255};
    else if (theme == "Pistache Pastel") accent = {205, 245, 175, 255};
    else if (theme == "Aguamarina Pastel") accent = {165, 240, 235, 255};
    else if (theme == "Lila Pastel") accent = {190, 185, 255, 255};
    else if (theme == "Malva Pastel") accent = {245, 180, 225, 255};

    return {{0, 0, 0, 255}, {18, 18, 22, 255}, {24, 24, 30, 255}, accent, {255, 255, 255}, {175, 175, 190}};
}

static int parseAgeNumber(std::string const& rating) {
    if (rating.find("16") != std::string::npos) return 16;
    if (rating.find("12") != std::string::npos) return 12;
    if (rating.find("7") != std::string::npos) return 7;
    return 0;
}

static bool isAllowedBySettings(std::string const& rating, bool hasFlashes) {
    if (hasFlashes && Mod::get()->getSettingValue<bool>("hide-flashes")) {
        return false;
    }
    std::string filter = Mod::get()->getSettingValue<std::string>("age-filter");
    int age = parseAgeNumber(rating);
    if (filter == "Solo 0+ (Familiar)") return age == 0;
    if (filter == "7+ y menores") return age <= 7;
    if (filter == "12+ y menores") return age <= 12;
    return true;
}

struct ChannelInfo {
    std::string author;
    std::string ytHandle;
    std::string gdAccount;
    int gdAccountID = 0;
};

struct VideoItem {
    std::string id;
    std::string title;
    std::string author;
    std::string ytHandle;
    std::string gdAccount;
    int gdAccountID = 0;
    std::string category;
    std::string lang;
    std::string source;
    std::string duration;
    std::string rating;
    std::string customThumb;
    int levelID = 0;
    int hype = 0;
    bool isShort = false;
    bool flashes = false;
};

struct CommunityPost {
    std::string author;
    std::string handle;
    std::string text;
    std::string date;
    int likes = 0;
};

static std::string cleanForBMFont(std::string const& input) {
    std::string out;
    out.reserve(input.size());
    bool lastSpace = false;
    for (size_t i = 0; i < input.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(input[i]);
        if (c >= 32 && c <= 126) {
            out.push_back(static_cast<char>(c));
            lastSpace = (c == ' ');
        } else {
            if (!lastSpace && !out.empty()) {
                out.push_back(' ');
                lastSpace = true;
            }
            if ((c & 0xE0) == 0xC0) i += 1;
            else if ((c & 0xF0) == 0xE0) i += 2;
            else if ((c & 0xF8) == 0xF0) i += 3;
        }
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

static std::string toLowerASCII(std::string const& s) {
    std::string out = s;
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return out;
}

// Pantalla de reproduccion estilo YouTube (Reproductor grande izquierda + Recomendados derecha)
class GeoTubeWatchLayer : public CCLayer {
protected:
    VideoItem m_current;
    std::vector<VideoItem> m_allVideos;
    ScrollLayer* m_recScroll = nullptr;
    CCLayerColor* m_playerBox = nullptr;
    CCLabelBMFont* m_statusLbl = nullptr;
    std::vector<std::shared_ptr<async::TaskHolder<web::WebResponse>>> m_listeners;

    bool init(VideoItem current, std::vector<VideoItem> allVideos) {
        if (!CCLayer::init()) return false;
        m_current = current;
        m_allVideos = allVideos;

        // Registrar en historial
        std::string hist = Mod::get()->getSavedValue<std::string>("watch_history", "");
        if (hist.find(m_current.id) == std::string::npos) {
            hist = m_current.id + "," + hist;
            if (hist.size() > 300) hist = hist.substr(0, 300);
            Mod::get()->setSavedValue("watch_history", hist);
        }

        auto pal = getThemePalette();
        auto winSize = CCDirector::sharedDirector()->getWinSize();

        auto bg = CCLayerColor::create(pal.bg, winSize.width, winSize.height);
        this->addChild(bg, -10);

        // Barra superior
        auto topBar = CCLayerColor::create(pal.bar, winSize.width, 32.f);
        topBar->setPosition({0.f, winSize.height - 32.f});
        this->addChild(topBar, 2);

        auto topMenu = CCMenu::create();
        topMenu->setPosition({0.f, 0.f});
        this->addChild(topMenu, 5);

        auto backSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
        backSpr->setScale(0.65f);
        auto backBtn = CCMenuItemSpriteExtra::create(backSpr, this, menu_selector(GeoTubeWatchLayer::onBack));
        backBtn->setPosition({20.f, winSize.height - 16.f});
        topMenu->addChild(backBtn);

        auto headerLbl = CCLabelBMFont::create("GeoTube Player | Sin anuncios", "bigFont.fnt");
        headerLbl->setScale(0.4f);
        headerLbl->setAnchorPoint({0.f, 0.5f});
        headerLbl->setColor(pal.textMain);
        headerLbl->setPosition({42.f, winSize.height - 16.f});
        this->addChild(headerLbl, 5);

        // Columna Izquierda (65% ancho): Video + Info + Acciones
        float leftW = winSize.width * 0.64f;
        float leftX = 10.f;
        float playerH = leftW * 0.52f;
        if (playerH > winSize.height - 125.f) playerH = winSize.height - 125.f;
        float playerY = winSize.height - 38.f - playerH;

        auto accentFrame = CCLayerColor::create(pal.accent, leftW + 4.f, playerH + 4.f);
        accentFrame->setPosition({leftX - 2.f, playerY - 2.f});
        this->addChild(accentFrame, 1);

        m_playerBox = CCLayerColor::create({0, 0, 0, 255}, leftW, playerH);
        m_playerBox->setPosition({leftX, playerY});
        this->addChild(m_playerBox, 2);

        // Cargar miniatura de fondo en el reproductor mientras abre el embed
        std::string thumbUrl = !m_current.customThumb.empty()
            ? m_current.customThumb
            : fmt::format("https://i.ytimg.com/vi/{}/hqdefault.jpg", m_current.id);
        auto tListener = std::make_shared<async::TaskHolder<web::WebResponse>>();
        m_listeners.push_back(tListener);
        auto req = web::WebRequest();
        tListener->spawn(req.get(thumbUrl), [this, leftW, playerH](web::WebResponse res) {
            if (!res.ok() || !m_playerBox) return;
            auto bytes = res.data();
            if (bytes.empty()) return;
            auto img = new CCImage();
            if (img->initWithImageData(const_cast<uint8_t*>(bytes.data()), bytes.size())) {
                auto tex = new CCTexture2D();
                if (tex->initWithImage(img)) {
                    auto spr = CCSprite::createWithTexture(tex);
                    if (spr) {
                        spr->setScaleX(leftW / spr->getContentSize().width);
                        spr->setScaleY(playerH / spr->getContentSize().height);
                        spr->setPosition({leftW / 2.f, playerH / 2.f});
                        spr->setOpacity(110);
                        m_playerBox->addChild(spr, 0);
                    }
                    tex->release();
                }
            }
            img->release();
        });

        m_statusLbl = CCLabelBMFont::create("Listo para reproducir", "bigFont.fnt");
        m_statusLbl->setScale(0.42f);
        m_statusLbl->setPosition({leftW / 2.f, playerH / 2.f + 16.f});
        m_playerBox->addChild(m_statusLbl, 5);

        auto bigPlaySpr = CCSprite::createWithSpriteFrameName("GJ_playBtn2_001.png");
        bigPlaySpr->setScale(0.48f);
        auto bigPlayBtn = CCMenuItemSpriteExtra::create(bigPlaySpr, this, menu_selector(GeoTubeWatchLayer::onLaunchVideo));
        bigPlayBtn->setPosition({leftX + leftW / 2.f, playerY + playerH / 2.f - 16.f});
        topMenu->addChild(bigPlayBtn);

        // Alerta de flashes si aplica
        if (m_current.flashes) {
            auto flashBar = CCLayerColor::create({200, 140, 0, 230}, leftW, 16.f);
            flashBar->setPosition({leftX, playerY + playerH - 16.f});
            this->addChild(flashBar, 6);
            auto flashTxt = CCLabelBMFont::create("! ADVERTENCIA: Este video contiene destellos y luces parpadeantes", "chatFont.fnt");
            flashTxt->setScale(0.55f);
            flashTxt->setPosition({leftX + leftW / 2.f, playerY + playerH - 8.f});
            this->addChild(flashTxt, 7);
        }

        // Titulo debajo del video
        std::string cleanTitle = cleanForBMFont(m_current.title);
        if (cleanTitle.size() > 62) cleanTitle = cleanTitle.substr(0, 59) + "...";
        auto vTitle = CCLabelBMFont::create(cleanTitle.c_str(), "bigFont.fnt");
        vTitle->setScale(0.38f);
        vTitle->setAnchorPoint({0.f, 0.5f});
        vTitle->setColor(pal.textMain);
        vTitle->setPosition({leftX, playerY - 14.f});
        this->addChild(vTitle, 5);

        // Autor + Clasificacion + Duracion
        auto vAuthor = CCLabelBMFont::create(
            fmt::format("{}  |  {}  |  Clasificacion: {}", cleanForBMFont(m_current.author), m_current.duration, m_current.rating).c_str(),
            "goldFont.fnt"
        );
        vAuthor->setScale(0.45f);
        vAuthor->setAnchorPoint({0.f, 0.5f});
        vAuthor->setPosition({leftX, playerY - 30.f});
        this->addChild(vAuthor, 5);

        // Fila de botones estilo YouTube (Suscribirse, Hype, Navegador, Jugar Nivel)
        float btnY = playerY - 54.f;
        float curBtnX = leftX + 42.f;

        bool isSub = Mod::get()->getSavedValue<bool>(fmt::format("sub_{}", m_current.gdAccountID), false);
        auto subSpr = ButtonSprite::create(isSub ? "Suscrito" : "Suscribirse", "bigFont.fnt", isSub ? "GJ_button_04.png" : "GJ_button_05.png", 0.55f);
        subSpr->setScale(0.58f);
        auto subBtn = CCMenuItemSpriteExtra::create(subSpr, this, menu_selector(GeoTubeWatchLayer::onToggleSub));
        subBtn->setPosition({curBtnX, btnY});
        topMenu->addChild(subBtn);
        curBtnX += 84.f;

        auto hypeSpr = ButtonSprite::create("Hype +1", "goldFont.fnt", "GJ_button_01.png", 0.55f);
        hypeSpr->setScale(0.58f);
        auto hypeBtn = CCMenuItemSpriteExtra::create(hypeSpr, this, menu_selector(GeoTubeWatchLayer::onHype));
        hypeBtn->setPosition({curBtnX, btnY});
        topMenu->addChild(hypeBtn);
        curBtnX += 76.f;

        auto webSpr = ButtonSprite::create("Navegador", "bigFont.fnt", "GJ_button_04.png", 0.55f);
        webSpr->setScale(0.58f);
        auto webBtn = CCMenuItemSpriteExtra::create(webSpr, this, menu_selector(GeoTubeWatchLayer::onOpenBrowser));
        webBtn->setPosition({curBtnX, btnY});
        topMenu->addChild(webBtn);
        curBtnX += 86.f;

        // Opcion revolucionaria: Boton Jugar Nivel directo en GD
        if (m_current.levelID > 0) {
            auto playLvlSpr = ButtonSprite::create(fmt::format("Jugar ID {}", m_current.levelID).c_str(), "bigFont.fnt", "GJ_button_01.png", 0.55f);
            playLvlSpr->setScale(0.58f);
            auto playLvlBtn = CCMenuItemSpriteExtra::create(playLvlSpr, this, menu_selector(GeoTubeWatchLayer::onPlayGDLevel));
            playLvlBtn->setPosition({curBtnX + 12.f, btnY});
            topMenu->addChild(playLvlBtn);
        }

        // Columna Derecha (33% ancho): Siguientes Videos / Recomendados
        float rightX = leftX + leftW + 10.f;
        float rightW = winSize.width - rightX - 8.f;
        float rightH = winSize.height - 40.f;

        auto recBg = CCLayerColor::create(pal.bar, rightW, rightH);
        recBg->setPosition({rightX, 6.f});
        this->addChild(recBg, 1);

        auto recHeader = CCLabelBMFont::create("Siguientes videos", "bigFont.fnt");
        recHeader->setScale(0.35f);
        recHeader->setAnchorPoint({0.f, 0.5f});
        recHeader->setColor(pal.textMain);
        recHeader->setPosition({rightX + 6.f, rightH - 6.f});
        this->addChild(recHeader, 5);

        m_recScroll = ScrollLayer::create({rightW - 6.f, rightH - 22.f});
        m_recScroll->setPosition({rightX + 3.f, 8.f});
        this->addChild(m_recScroll, 3);

        this->populateRecommendations();
        this->setKeypadEnabled(true);
        this->onLaunchVideo(nullptr);
        return true;
    }

    void populateRecommendations() {
        if (!m_recScroll) return;
        float w = m_recScroll->getContentSize().width;
        float h = m_recScroll->getContentSize().height;

        std::vector<VideoItem> recs;
        for (auto const& v : m_allVideos) {
            if (v.id == m_current.id) continue;
            if (!isAllowedBySettings(v.rating, v.flashes)) continue;
            recs.push_back(v);
        }

        float itemH = 44.f;
        float totalH = std::max(h, static_cast<float>(recs.size()) * (itemH + 4.f) + 6.f);
        m_recScroll->m_contentLayer->setContentSize({w, totalH});

        auto menu = CCMenu::create();
        menu->setPosition({0.f, 0.f});
        m_recScroll->m_contentLayer->addChild(menu, 5);

        auto pal = getThemePalette();
        for (size_t i = 0; i < recs.size(); ++i) {
            auto const& v = recs[i];
            float topY = totalH - 4.f - static_cast<float>(i) * (itemH + 4.f);
            float midY = topY - itemH / 2.f;

            auto rowBg = CCLayerColor::create(pal.card, w - 4.f, itemH);
            rowBg->setPosition({2.f, topY - itemH});
            m_recScroll->m_contentLayer->addChild(rowBg, 1);

            std::string shortT = cleanForBMFont(v.title);
            if (shortT.size() > 24) shortT = shortT.substr(0, 21) + "...";

            auto tLbl = CCLabelBMFont::create(shortT.c_str(), "bigFont.fnt");
            tLbl->setScale(0.28f);
            tLbl->setAnchorPoint({0.f, 0.5f});
            tLbl->setColor(pal.textMain);
            tLbl->setPosition({6.f, midY + 8.f});
            m_recScroll->m_contentLayer->addChild(tLbl, 3);

            auto aLbl = CCLabelBMFont::create(fmt::format("{} | {}", cleanForBMFont(v.author), v.rating).c_str(), "goldFont.fnt");
            aLbl->setScale(0.32f);
            aLbl->setAnchorPoint({0.f, 0.5f});
            aLbl->setPosition({6.f, midY - 9.f});
            m_recScroll->m_contentLayer->addChild(aLbl, 3);

            auto goSpr = ButtonSprite::create(">", "bigFont.fnt", "GJ_button_01.png", 0.5f);
            goSpr->setScale(0.45f);
            auto goBtn = CCMenuItemSpriteExtra::create(goSpr, this, menu_selector(GeoTubeWatchLayer::onSelectRec));
            goBtn->setUserObject("rec_id"_spr, CCString::create(v.id));
            goBtn->setPosition({w - 16.f, midY});
            menu->addChild(goBtn);
        }
        m_recScroll->moveToTop();
    }

    void onSelectRec(CCObject* sender) {
        auto btn = typeinfo_cast<CCMenuItemSpriteExtra*>(sender);
        if (!btn) return;
        auto idStr = typeinfo_cast<CCString*>(btn->getUserObject("rec_id"_spr));
        if (!idStr) return;
        for (auto const& v : m_allVideos) {
            if (v.id == idStr->getCString()) {
                CCDirector::sharedDirector()->replaceScene(
                    CCTransitionFade::create(0.2f, GeoTubeWatchLayer::scene(v, m_allVideos))
                );
                break;
            }
        }
    }

    void onLaunchVideo(CCObject*) {
        std::string embedUrl = fmt::format("https://www.youtube-nocookie.com/embed/{}?autoplay=1&rel=0", m_current.id);
        bool forceBrowser = Mod::get()->getSettingValue<bool>("force-external-browser");

        if (forceBrowser) {
            web::openLinkInBrowser(fmt::format("https://www.youtube.com/watch?v={}", m_current.id));
            if (m_statusLbl) m_statusLbl->setString("Abierto en navegador");
            return;
        }

#ifdef GEODE_IS_WINDOWS
        std::string cmd = fmt::format("--app=\"{}\" --window-size=960,540", embedUrl);
        HINSTANCE res = ShellExecuteA(nullptr, "open", "msedge.exe", cmd.c_str(), nullptr, SW_SHOWNORMAL);
        if (reinterpret_cast<intptr_t>(res) <= 32) {
            ShellExecuteA(nullptr, "open", "chrome.exe", cmd.c_str(), nullptr, SW_SHOWNORMAL);
        }
        if (m_statusLbl) m_statusLbl->setString("Reproduciendo en ventana acoplada");
#else
        web::openLinkInBrowser(embedUrl);
        if (m_statusLbl) m_statusLbl->setString("Reproduciendo video...");
#endif
    }

    void onOpenBrowser(CCObject*) {
        web::openLinkInBrowser(fmt::format("https://www.youtube.com/watch?v={}", m_current.id));
    }

    void onToggleSub(CCObject*) {
        std::string key = fmt::format("sub_{}", m_current.author);
        bool cur = Mod::get()->getSavedValue<bool>(key, false);
        Mod::get()->setSavedValue(key, !cur);
        FLAlertLayer::create("GeoTube", !cur ? "Suscrito a este canal." : "Suscripcion cancelada.", "OK")->show();
    }

    void onHype(CCObject*) {
        std::string key = fmt::format("hyped_{}", m_current.id);
        if (Mod::get()->getSavedValue<bool>(key, false)) {
            FLAlertLayer::create("GeoTube", "Ya diste Hype a este video.", "OK")->show();
            return;
        }
        Mod::get()->setSavedValue(key, true);
        FLAlertLayer::create("GeoTube", "Hype enviado! Gracias por apoyar el video.", "OK")->show();
    }

    void onPlayGDLevel(CCObject*) {
        if (m_current.levelID <= 0) return;
        clipboard::write(fmt::format("{}", m_current.levelID));
        auto searchObj = GJSearchObject::create(SearchType::Search, fmt::format("{}", m_current.levelID));
        auto browser = LevelBrowserLayer::scene(searchObj);
        CCDirector::sharedDirector()->pushScene(CCTransitionFade::create(0.3f, browser));
    }

    void onBack(CCObject*) {
        CCDirector::sharedDirector()->popSceneWithTransition(0.25f, PopTransition::kPopTransitionFade);
    }

    void keyBackClicked() override {
        this->onBack(nullptr);
    }

public:
    static GeoTubeWatchLayer* create(VideoItem current, std::vector<VideoItem> allVideos) {
        auto ret = new GeoTubeWatchLayer();
        if (ret && ret->init(current, allVideos)) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    static CCScene* scene(VideoItem current, std::vector<VideoItem> allVideos) {
        auto sc = CCScene::create();
        sc->addChild(GeoTubeWatchLayer::create(current, allVideos));
        return sc;
    }
};

// Pantalla principal de GeoTube con 5 pestanas inferiores y catalogo scrollable centrado
class GeoTubeLayer : public CCLayer {
protected:
    std::vector<VideoItem> m_allVideos;
    std::vector<CommunityPost> m_posts;
    std::map<int, ChannelInfo> m_channels;

    std::string m_bottomTab = "home"; // home, shorts, memes, community, library
    std::string m_selectedCategory = "all"; // all, video, showcase, news, frame-counter
    std::string m_selectedLang = "all";
    std::string m_searchQuery = "";

    CCMenu* m_topTabsMenu = nullptr;
    CCMenu* m_bottomTabsMenu = nullptr;
    ScrollLayer* m_scrollLayer = nullptr;
    CCLabelBMFont* m_statusLabel = nullptr;
    TextInput* m_searchInput = nullptr;

    async::TaskHolder<web::WebResponse> m_jsonListener;
    std::vector<std::shared_ptr<async::TaskHolder<web::WebResponse>>> m_thumbListeners;

    bool init() override {
        if (!CCLayer::init()) return false;

        auto pal = getThemePalette();
        auto winSize = CCDirector::sharedDirector()->getWinSize();

        auto bg = CCLayerColor::create(pal.bg, winSize.width, winSize.height);
        this->addChild(bg, -10);

        // Barra superior
        auto topBar = CCLayerColor::create(pal.bar, winSize.width, 36.f);
        topBar->setPosition({0.f, winSize.height - 36.f});
        this->addChild(topBar, 1);

        auto topMenu = CCMenu::create();
        topMenu->setPosition({0.f, 0.f});
        this->addChild(topMenu, 6);

        auto backSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
        backSpr->setScale(0.7f);
        auto backBtn = CCMenuItemSpriteExtra::create(backSpr, this, menu_selector(GeoTubeLayer::onBack));
        backBtn->setPosition({20.f, winSize.height - 18.f});
        topMenu->addChild(backBtn);

        // Logo mas grande y nitido arriba a la izquierda
        if (auto logoSpr = CCSprite::create("logo.png"_spr)) {
            logoSpr->setScale(0.115f);
            logoSpr->setPosition({48.f, winSize.height - 18.f});
            this->addChild(logoSpr, 6);
        }

        auto titleLbl = CCLabelBMFont::create("GeoTube", "bigFont.fnt");
        titleLbl->setScale(0.48f);
        titleLbl->setAnchorPoint({0.f, 0.5f});
        titleLbl->setColor(pal.textMain);
        titleLbl->setPosition({70.f, winSize.height - 18.f});
        this->addChild(titleLbl, 6);

        // Barra de busqueda en el centro superior
        m_searchInput = TextInput::create(160.f, "Buscar videos, nivel...", "chatFont.fnt");
        m_searchInput->setPosition({winSize.width / 2.f + 16.f, winSize.height - 18.f});
        m_searchInput->setScale(0.82f);
        m_searchInput->setCallback([this](std::string const& text) {
            m_searchQuery = toLowerASCII(text);
            this->rebuildFeed();
        });
        this->addChild(m_searchInput, 6);

        // Boton Recargar
        auto reloadSpr = CCSprite::createWithSpriteFrameName("GJ_updateBtn_001.png");
        reloadSpr->setScale(0.52f);
        auto reloadBtn = CCMenuItemSpriteExtra::create(reloadSpr, this, menu_selector(GeoTubeLayer::onReload));
        reloadBtn->setPosition({winSize.width - 50.f, winSize.height - 18.f});
        topMenu->addChild(reloadBtn);

        // Boton Engranaje (Abre configuracion nativa de Geode con 26 temas y filtro de madurez)
        auto gearSpr = CCSprite::createWithSpriteFrameName("GJ_optionsBtn_001.png");
        gearSpr->setScale(0.52f);
        auto gearBtn = CCMenuItemSpriteExtra::create(gearSpr, this, menu_selector(GeoTubeLayer::onOpenGeodeSettings));
        gearBtn->setPosition({winSize.width - 20.f, winSize.height - 18.f});
        topMenu->addChild(gearBtn);

        // Barra de categorias superiores
        auto filterBar = CCLayerColor::create(pal.bg, winSize.width, 28.f);
        filterBar->setPosition({0.f, winSize.height - 64.f});
        this->addChild(filterBar, 1);

        m_topTabsMenu = CCMenu::create();
        m_topTabsMenu->setPosition({0.f, 0.f});
        this->addChild(m_topTabsMenu, 6);
        this->rebuildTopTabs();

        // Area central de Scroll perfectamente centrada y acotada
        float feedTop = winSize.height - 66.f;
        float feedBottom = 38.f;
        float feedHeight = feedTop - feedBottom;
        float feedWidth = winSize.width - 16.f;

        m_scrollLayer = ScrollLayer::create({feedWidth, feedHeight});
        m_scrollLayer->setPosition({8.f, feedBottom});
        this->addChild(m_scrollLayer, 2);

        m_statusLabel = CCLabelBMFont::create("Cargando GeoTube...", "bigFont.fnt");
        m_statusLabel->setScale(0.45f);
        m_statusLabel->setColor(pal.textMain);
        m_statusLabel->setPosition({winSize.width / 2.f, winSize.height / 2.f});
        this->addChild(m_statusLabel, 6);

        // Barra inferior estilo App (5 pestanas: Inicio, Shorts, Memes, Comunidad, Biblioteca)
        auto bottomBar = CCLayerColor::create(pal.bar, winSize.width, 36.f);
        bottomBar->setPosition({0.f, 0.f});
        this->addChild(bottomBar, 4);

        auto accentLine = CCLayerColor::create(pal.accent, winSize.width, 1.5f);
        accentLine->setPosition({0.f, 36.f});
        this->addChild(accentLine, 5);

        m_bottomTabsMenu = CCMenu::create();
        m_bottomTabsMenu->setPosition({0.f, 0.f});
        this->addChild(m_bottomTabsMenu, 6);
        this->rebuildBottomTabs();

        this->setKeypadEnabled(true);
        this->fetchCatalog();
        return true;
    }

    void rebuildTopTabs() {
        if (!m_topTabsMenu) return;
        m_topTabsMenu->removeAllChildren();

        if (m_bottomTab != "home") return;

        auto winSize = CCDirector::sharedDirector()->getWinSize();
        float y = winSize.height - 50.f;

        auto addTab = [&](std::string const& label, float x, bool active, SEL_MenuHandler cb) {
            auto spr = ButtonSprite::create(
                label.c_str(),
                "bigFont.fnt",
                active ? "GJ_button_05.png" : "GJ_button_04.png",
                0.5f
            );
            spr->setScale(0.46f);
            auto btn = CCMenuItemSpriteExtra::create(spr, this, cb);
            btn->setPosition({x, y});
            m_topTabsMenu->addChild(btn);
        };

        addTab("Todo", 34.f, m_selectedCategory == "all", menu_selector(GeoTubeLayer::onCatAll));
        addTab("Videos", 86.f, m_selectedCategory == "video", menu_selector(GeoTubeLayer::onCatVideos));
        addTab("Showcase", 148.f, m_selectedCategory == "showcase", menu_selector(GeoTubeLayer::onCatShowcase));
        addTab("Noticias", 214.f, m_selectedCategory == "news", menu_selector(GeoTubeLayer::onCatNews));
        addTab("Frame Counter", 294.f, m_selectedCategory == "frame-counter", menu_selector(GeoTubeLayer::onCatFrame));

        float rightX = winSize.width - 34.f;
        addTab("EN", rightX, m_selectedLang == "en", menu_selector(GeoTubeLayer::onLangEn));
        addTab("ES", rightX - 42.f, m_selectedLang == "es", menu_selector(GeoTubeLayer::onLangEs));
        addTab("Todos", rightX - 94.f, m_selectedLang == "all", menu_selector(GeoTubeLayer::onLangAll));
    }

    void rebuildBottomTabs() {
        if (!m_bottomTabsMenu) return;
        m_bottomTabsMenu->removeAllChildren();

        auto winSize = CCDirector::sharedDirector()->getWinSize();
        float step = winSize.width / 5.f;

        auto addBottom = [&](std::string const& label, int idx, bool active, SEL_MenuHandler cb) {
            float x = step * (static_cast<float>(idx) + 0.5f);
            auto spr = ButtonSprite::create(
                label.c_str(),
                "bigFont.fnt",
                active ? "GJ_button_01.png" : "GJ_button_04.png",
                0.55f
            );
            spr->setScale(0.5f);
            auto btn = CCMenuItemSpriteExtra::create(spr, this, cb);
            btn->setPosition({x, 18.f});
            m_bottomTabsMenu->addChild(btn);
        };

        addBottom("Inicio", 0, m_bottomTab == "home", menu_selector(GeoTubeLayer::onTabHome));
        addBottom("Shorts", 1, m_bottomTab == "shorts", menu_selector(GeoTubeLayer::onTabShorts));
        addBottom("Memes", 2, m_bottomTab == "memes", menu_selector(GeoTubeLayer::onTabMemes));
        addBottom("Comunidad", 3, m_bottomTab == "community", menu_selector(GeoTubeLayer::onTabCommunity));
        addBottom("Biblioteca", 4, m_bottomTab == "library", menu_selector(GeoTubeLayer::onTabLibrary));
    }

    void onTabHome(CCObject*) { m_bottomTab = "home"; rebuildTopTabs(); rebuildBottomTabs(); rebuildFeed(); }
    void onTabShorts(CCObject*) { m_bottomTab = "shorts"; rebuildTopTabs(); rebuildBottomTabs(); rebuildFeed(); }
    void onTabMemes(CCObject*) { m_bottomTab = "memes"; rebuildTopTabs(); rebuildBottomTabs(); rebuildFeed(); }
    void onTabCommunity(CCObject*) { m_bottomTab = "community"; rebuildTopTabs(); rebuildBottomTabs(); rebuildFeed(); }
    void onTabLibrary(CCObject*) { m_bottomTab = "library"; rebuildTopTabs(); rebuildBottomTabs(); rebuildFeed(); }

    void onCatAll(CCObject*) { m_selectedCategory = "all"; rebuildTopTabs(); rebuildFeed(); }
    void onCatVideos(CCObject*) { m_selectedCategory = "video"; rebuildTopTabs(); rebuildFeed(); }
    void onCatShowcase(CCObject*) { m_selectedCategory = "showcase"; rebuildTopTabs(); rebuildFeed(); }
    void onCatNews(CCObject*) { m_selectedCategory = "news"; rebuildTopTabs(); rebuildFeed(); }
    void onCatFrame(CCObject*) { m_selectedCategory = "frame-counter"; rebuildTopTabs(); rebuildFeed(); }

    void onLangAll(CCObject*) { m_selectedLang = "all"; rebuildTopTabs(); rebuildFeed(); }
    void onLangEs(CCObject*) { m_selectedLang = "es"; rebuildTopTabs(); rebuildFeed(); }
    void onLangEn(CCObject*) { m_selectedLang = "en"; rebuildTopTabs(); rebuildFeed(); }

    void onReload(CCObject*) { this->fetchCatalog(); }

    void onOpenGeodeSettings(CCObject*) {
        geode::openSettingsPopup(Mod::get(), false);
    }

    void fetchCatalog() {
        if (m_statusLabel) {
            m_statusLabel->setVisible(true);
            m_statusLabel->setString("Descargando catalogo...");
        }

        auto req = web::WebRequest();
        m_jsonListener.spawn(
            req.get("https://raw.githubusercontent.com/gael2ian2-blip/GeoTube/main/videos.json"),
            [this](web::WebResponse res) {
                if (!res.ok()) {
                    if (m_statusLabel) m_statusLabel->setString("Error de red al cargar videos.json");
                    return;
                }
                auto jsonRes = res.json();
                if (!jsonRes) {
                    if (m_statusLabel) m_statusLabel->setString("Error en formato de videos.json");
                    return;
                }
                this->parseCatalog(jsonRes.unwrap());
            }
        );
    }

    void parseCatalog(matjson::Value const& root) {
        m_allVideos.clear();
        m_posts.clear();
        m_channels.clear();

        if (root.contains("channels") && root["channels"].isObject()) {
            for (auto const& [k, v] : root["channels"]) {
                ChannelInfo ch;
                ch.author = v["author"].asString().unwrapOr("Creador");
                ch.ytHandle = v["ytHandle"].asString().unwrapOr("");
                ch.gdAccount = v["gdAccount"].asString().unwrapOr("");
                ch.gdAccountID = static_cast<int>(v["gdAccountID"].asInt().unwrapOr(0));
                if (ch.gdAccountID > 0) m_channels[ch.gdAccountID] = ch;
            }
        }

        if (root.contains("items") && root["items"].isArray()) {
            for (auto const& item : root["items"]) {
                VideoItem v;
                v.id = item["id"].asString().unwrapOr("");
                v.title = item["title"].asString().unwrapOr("Sin titulo");
                v.gdAccountID = static_cast<int>(item["gdAccountID"].asInt().unwrapOr(0));
                v.category = item["category"].asString().unwrapOr("video");
                v.lang = item["lang"].asString().unwrapOr("es");
                v.source = item["source"].asString().unwrapOr("official");
                v.duration = item["duration"].asString().unwrapOr("0:00");
                v.rating = item["rating"].asString().unwrapOr("0+");
                v.customThumb = item["customThumb"].asString().unwrapOr("");
                v.levelID = static_cast<int>(item["levelID"].asInt().unwrapOr(0));
                v.hype = static_cast<int>(item["hype"].asInt().unwrapOr(0));
                v.isShort = item["isShort"].asBool().unwrapOr(false);
                v.flashes = item["flashes"].asBool().unwrapOr(false);

                if (v.gdAccountID > 0 && m_channels.count(v.gdAccountID)) {
                    auto const& ch = m_channels[v.gdAccountID];
                    v.author = ch.author;
                    v.ytHandle = ch.ytHandle;
                    v.gdAccount = ch.gdAccount;
                } else {
                    v.author = item["author"].asString().unwrapOr("Comunidad GD");
                }

                if (!v.id.empty()) m_allVideos.push_back(v);
            }
        }

        if (root.contains("community") && root["community"].isArray()) {
            for (auto const& p : root["community"]) {
                CommunityPost post;
                post.author = p["author"].asString().unwrapOr("Gael7Soy");
                post.handle = p["handle"].asString().unwrapOr("@Gael7Soy");
                post.text = p["text"].asString().unwrapOr("");
                post.date = p["date"].asString().unwrapOr("Hoy");
                post.likes = static_cast<int>(p["likes"].asInt().unwrapOr(0));
                m_posts.push_back(post);
            }
        }

        this->rebuildFeed();
    }

    void rebuildFeed() {
        if (!m_scrollLayer) return;
        m_scrollLayer->m_contentLayer->removeAllChildren();
        m_thumbListeners.clear();

        auto pal = getThemePalette();
        float scrollW = m_scrollLayer->getContentSize().width;
        float scrollH = m_scrollLayer->getContentSize().height;

        // Pestana Comunidad (Publicaciones)
        if (m_bottomTab == "community") {
            if (m_statusLabel) m_statusLabel->setVisible(false);
            float postH = 62.f;
            float totalH = std::max(scrollH, static_cast<float>(m_posts.size()) * (postH + 8.f) + 12.f);
            m_scrollLayer->m_contentLayer->setContentSize({scrollW, totalH});

            for (size_t i = 0; i < m_posts.size(); ++i) {
                auto const& p = m_posts[i];
                float topY = totalH - 6.f - static_cast<float>(i) * (postH + 8.f);

                auto card = CCLayerColor::create(pal.card, scrollW - 8.f, postH);
                card->setPosition({4.f, topY - postH});
                m_scrollLayer->m_contentLayer->addChild(card, 1);

                auto head = CCLabelBMFont::create(
                    fmt::format("{} ({})  |  {}", cleanForBMFont(p.author), cleanForBMFont(p.handle), p.date).c_str(),
                    "goldFont.fnt"
                );
                head->setScale(0.42f);
                head->setAnchorPoint({0.f, 0.5f});
                head->setPosition({12.f, topY - 14.f});
                m_scrollLayer->m_contentLayer->addChild(head, 3);

                auto body = CCLabelBMFont::create(cleanForBMFont(p.text).c_str(), "chatFont.fnt");
                body->setScale(0.68f);
                body->setAnchorPoint({0.f, 0.5f});
                body->setColor(pal.textMain);
                body->setPosition({12.f, topY - 38.f});
                m_scrollLayer->m_contentLayer->addChild(body, 3);
            }
            m_scrollLayer->moveToTop();
            return;
        }

        // Filtrar videos segun pestana
        std::vector<VideoItem> filtered;
        std::string hist = Mod::get()->getSavedValue<std::string>("watch_history", "");

        for (auto const& v : m_allVideos) {
            if (!isAllowedBySettings(v.rating, v.flashes)) continue;

            if (m_bottomTab == "shorts") {
                if (!v.isShort) continue;
            } else if (m_bottomTab == "memes") {
                if (v.category != "memes") continue;
            } else if (m_bottomTab == "library") {
                bool isSub = Mod::get()->getSavedValue<bool>(fmt::format("sub_{}", v.author), false);
                bool inHist = (hist.find(v.id) != std::string::npos);
                if (!isSub && !inHist) continue;
            } else {
                // Pestana Inicio (home)
                if (m_selectedCategory != "all" && v.category != m_selectedCategory) continue;
                if (m_selectedLang != "all" && v.lang != m_selectedLang) continue;
            }

            if (!m_searchQuery.empty()) {
                std::string hay = toLowerASCII(v.title + " " + v.author + " " + fmt::format("{}", v.levelID));
                if (hay.find(m_searchQuery) == std::string::npos) continue;
            }
            filtered.push_back(v);
        }

        // Encabezado de perfil en Biblioteca
        float headerOffset = 0.f;
        if (m_bottomTab == "library") {
            headerOffset = 46.f;
        }

        if (filtered.empty() && m_bottomTab != "library") {
            if (m_statusLabel) {
                m_statusLabel->setVisible(true);
                m_statusLabel->setString("No hay videos en esta seccion");
            }
            m_scrollLayer->m_contentLayer->setContentSize({scrollW, scrollH});
            return;
        }

        if (m_statusLabel) m_statusLabel->setVisible(false);

        float cardH = 62.f;
        float spacing = 6.f;
        float totalH = std::max(scrollH, headerOffset + static_cast<float>(filtered.size()) * (cardH + spacing) + 12.f);
        m_scrollLayer->m_contentLayer->setContentSize({scrollW, totalH});

        if (m_bottomTab == "library") {
            auto gm = GameManager::sharedState();
            std::string uName = gm ? gm->m_playerName : "Gael7Soy";
            int accID = GJAccountManager::sharedState() ? GJAccountManager::sharedState()->m_accountID : 0;

            auto profCard = CCLayerColor::create(pal.card, scrollW - 8.f, 38.f);
            profCard->setPosition({4.f, totalH - 42.f});
            m_scrollLayer->m_contentLayer->addChild(profCard, 1);

            auto icon = SimplePlayer::create(gm ? gm->getPlayerFrame() : 1);
            if (gm) {
                icon->setColor(gm->colorForIdx(gm->getPlayerColor()));
                icon->setSecondColor(gm->colorForIdx(gm->getPlayerColor2()));
            }
            icon->setScale(0.7f);
            icon->setPosition({24.f, totalH - 23.f});
            m_scrollLayer->m_contentLayer->addChild(icon, 3);

            auto pLbl = CCLabelBMFont::create(
                fmt::format("Biblioteca de {} (ID: {}) - Historial y Suscripciones", cleanForBMFont(uName), accID).c_str(),
                "goldFont.fnt"
            );
            pLbl->setScale(0.45f);
            pLbl->setAnchorPoint({0.f, 0.5f});
            pLbl->setPosition({46.f, totalH - 23.f});
            m_scrollLayer->m_contentLayer->addChild(pLbl, 3);
        }

        auto cardMenu = CCMenu::create();
        cardMenu->setPosition({0.f, 0.f});
        m_scrollLayer->m_contentLayer->addChild(cardMenu, 5);

        for (size_t i = 0; i < filtered.size(); ++i) {
            auto const& v = filtered[i];
            float topY = totalH - 6.f - headerOffset - static_cast<float>(i) * (cardH + spacing);
            float midY = topY - cardH / 2.f;

            auto cardBg = CCLayerColor::create(pal.card, scrollW - 8.f, cardH);
            cardBg->setPosition({4.f, topY - cardH});
            m_scrollLayer->m_contentLayer->addChild(cardBg, 1);

            // Miniatura
            auto thumbHolder = CCLayerColor::create({35, 35, 42, 255}, 96.f, 52.f);
            thumbHolder->setPosition({10.f, topY - cardH + 5.f});
            m_scrollLayer->m_contentLayer->addChild(thumbHolder, 2);

            // Duracion
            auto durBg = CCLayerColor::create({0, 0, 0, 220}, 30.f, 11.f);
            durBg->setPosition({74.f, topY - cardH + 7.f});
            m_scrollLayer->m_contentLayer->addChild(durBg, 4);

            auto durLbl = CCLabelBMFont::create(v.duration.c_str(), "chatFont.fnt");
            durLbl->setScale(0.46f);
            durLbl->setPosition({89.f, topY - cardH + 12.5f});
            m_scrollLayer->m_contentLayer->addChild(durLbl, 5);

            std::string thumbUrl = !v.customThumb.empty()
                ? v.customThumb
                : fmt::format("https://i.ytimg.com/vi/{}/mqdefault.jpg", v.id);

            auto listener = std::make_shared<async::TaskHolder<web::WebResponse>>();
            m_thumbListeners.push_back(listener);

            auto req = web::WebRequest();
            listener->spawn(req.get(thumbUrl), [thumbHolder](web::WebResponse res) {
                if (!res.ok()) return;
                auto bytes = res.data();
                if (bytes.empty()) return;

                auto img = new CCImage();
                if (img->initWithImageData(const_cast<uint8_t*>(bytes.data()), bytes.size())) {
                    auto tex = new CCTexture2D();
                    if (tex->initWithImage(img)) {
                        auto spr = CCSprite::createWithTexture(tex);
                        if (spr) {
                            spr->setScaleX(96.f / spr->getContentSize().width);
                            spr->setScaleY(52.f / spr->getContentSize().height);
                            spr->setPosition({48.f, 26.f});
                            thumbHolder->addChild(spr);
                        }
                        tex->release();
                    }
                }
                img->release();
            });

            // Titulo
            std::string cleanTitle = cleanForBMFont(v.title);
            if (cleanTitle.size() > 50) cleanTitle = cleanTitle.substr(0, 47) + "...";

            auto titleLbl = CCLabelBMFont::create(cleanTitle.c_str(), "bigFont.fnt");
            titleLbl->setScale(0.35f);
            titleLbl->setAnchorPoint({0.f, 0.5f});
            titleLbl->setColor(pal.textMain);
            titleLbl->setPosition({114.f, midY + 13.f});
            m_scrollLayer->m_contentLayer->addChild(titleLbl, 3);

            // Autor + Categoria + Idioma
            auto metaLbl = CCLabelBMFont::create(
                fmt::format("{}  |  {}  |  {}", cleanForBMFont(v.author), v.category, toLowerASCII(v.lang)).c_str(),
                "goldFont.fnt"
            );
            metaLbl->setScale(0.4f);
            metaLbl->setAnchorPoint({0.f, 0.5f});
            metaLbl->setPosition({114.f, midY - 10.f});
            m_scrollLayer->m_contentLayer->addChild(metaLbl, 3);

            // Insignia de madurez con color real (0+ verde, 7+ amarillo, 12+ naranja, 16+ rojo)
            ccColor4B rateCol = {30, 165, 80, 255};
            int ageNum = parseAgeNumber(v.rating);
            if (ageNum >= 16) rateCol = {215, 40, 40, 255};
            else if (ageNum >= 12) rateCol = {230, 125, 20, 255};
            else if (ageNum >= 7) rateCol = {215, 185, 20, 255};

            auto rateBg = CCLayerColor::create(rateCol, 24.f, 12.f);
            rateBg->setPosition({scrollW - 34.f, topY - cardH + 5.f});
            m_scrollLayer->m_contentLayer->addChild(rateBg, 3);

            auto rateLbl = CCLabelBMFont::create(v.rating.c_str(), "bigFont.fnt");
            rateLbl->setScale(0.26f);
            rateLbl->setPosition({scrollW - 22.f, topY - cardH + 11.f});
            m_scrollLayer->m_contentLayer->addChild(rateLbl, 4);

            // Alerta de Flashes si aplica
            if (v.flashes) {
                auto flashTag = CCLayerColor::create({190, 140, 0, 255}, 42.f, 12.f);
                flashTag->setPosition({scrollW - 80.f, topY - cardH + 5.f});
                m_scrollLayer->m_contentLayer->addChild(flashTag, 3);

                auto flashTxt = CCLabelBMFont::create("! FLASHES", "chatFont.fnt");
                flashTxt->setScale(0.45f);
                flashTxt->setPosition({scrollW - 59.f, topY - cardH + 11.f});
                m_scrollLayer->m_contentLayer->addChild(flashTxt, 4);
            }

            // Boton Ver
            auto playSpr = ButtonSprite::create("Ver", "bigFont.fnt", "GJ_button_01.png", 0.55f);
            playSpr->setScale(0.58f);
            auto playBtn = CCMenuItemSpriteExtra::create(playSpr, this, menu_selector(GeoTubeLayer::onWatchVideo));
            playBtn->setUserObject("video_id"_spr, CCString::create(v.id));
            playBtn->setPosition({scrollW - 32.f, midY + 9.f});
            cardMenu->addChild(playBtn);
        }

        m_scrollLayer->moveToTop();
    }

    void onWatchVideo(CCObject* sender) {
        auto btn = typeinfo_cast<CCMenuItemSpriteExtra*>(sender);
        if (!btn) return;
        auto idObj = typeinfo_cast<CCString*>(btn->getUserObject("video_id"_spr));
        if (!idObj) return;
        std::string targetId = idObj->getCString();

        for (auto const& v : m_allVideos) {
            if (v.id == targetId) {
                CCDirector::sharedDirector()->pushScene(
                    CCTransitionFade::create(0.25f, GeoTubeWatchLayer::scene(v, m_allVideos))
                );
                break;
            }
        }
    }

    void onBack(CCObject*) {
        CCDirector::sharedDirector()->popSceneWithTransition(0.25f, PopTransition::kPopTransitionFade);
    }

    void keyBackClicked() override {
        this->onBack(nullptr);
    }

public:
    static GeoTubeLayer* create() {
        auto ret = new GeoTubeLayer();
        if (ret && ret->init()) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    static CCScene* scene() {
        auto scene = CCScene::create();
        scene->addChild(GeoTubeLayer::create());
        return scene;
    }
};

class $modify(GeoTubeMenuLayer, MenuLayer) {
    bool init() override {
        if (!MenuLayer::init()) return false;

        if (auto bottomMenu = this->getChildByID("bottom-menu")) {
            auto iconSpr = CCSprite::create("logo.png"_spr);
            if (!iconSpr) {
                iconSpr = CCSprite::createWithSpriteFrameName("GJ_playBtn2_001.png");
            }
            iconSpr->setScale(0.115f);

            auto circleSpr = CircleButtonSprite::create(
                iconSpr,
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
        CCDirector::sharedDirector()->pushScene(
            CCTransitionFade::create(0.25f, GeoTubeLayer::scene())
        );
    }
};
