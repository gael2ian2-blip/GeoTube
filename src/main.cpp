#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/utils/web.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/ui/ScrollLayer.hpp>
#include <Geode/loader/Event.hpp>

#ifdef GEODE_IS_WINDOWS
#include <windows.h>
#include <shellapi.h>
#endif

using namespace geode::prelude;

struct ChannelInfo {
    std::string author;
    std::string ytHandle;
    std::string gdAccount;
    int gdAccountID = 0;
    std::string avatar;
    std::string banner;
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
    int hype = 0;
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

class InGamePlayerPopup : public geode::Popup {
protected:
    VideoItem m_video;

    bool init(VideoItem video) {
        if (!Popup::init(420.f, 265.f)) return false;
        m_video = video;

        this->setTitle(cleanForBMFont(m_video.title).substr(0, 38));

        auto winSize = m_mainLayer->getContentSize();

        auto screenBg = CCLayerColor::create({0, 0, 0, 255}, 380.f, 185.f);
        screenBg->setPosition({20.f, 45.f});
        m_mainLayer->addChild(screenBg);

        auto border = CCLayerColor::create({255, 130, 0, 255}, 384.f, 189.f);
        border->setPosition({18.f, 43.f});
        m_mainLayer->addChild(border, -1);

        auto statusTxt = CCLabelBMFont::create("Cargando reproductor...", "bigFont.fnt");
        statusTxt->setScale(0.38f);
        statusTxt->setPosition({winSize.width / 2.f, 145.f});
        statusTxt->setID("player-status"_spr);
        m_mainLayer->addChild(statusTxt, 5);

        auto subTxt = CCLabelBMFont::create(
            fmt::format("{} | {} | {}", cleanForBMFont(m_video.author), m_video.duration, m_video.rating).c_str(),
            "goldFont.fnt"
        );
        subTxt->setScale(0.42f);
        subTxt->setPosition({winSize.width / 2.f, 122.f});
        m_mainLayer->addChild(subTxt, 5);

        auto menu = CCMenu::create();
        menu->setPosition({0.f, 0.f});
        m_mainLayer->addChild(menu, 10);

        auto extSpr = ButtonSprite::create("Abrir en Navegador", "goldFont.fnt", "GJ_button_01.png", 0.65f);
        extSpr->setScale(0.75f);
        auto extBtn = CCMenuItemSpriteExtra::create(extSpr, this, menu_selector(InGamePlayerPopup::onOpenExternal));
        extBtn->setPosition({winSize.width / 2.f - 75.f, 24.f});
        menu->addChild(extBtn);

        bool isSub = Mod::get()->getSavedValue<bool>(fmt::format("sub_{}", m_video.gdAccountID), false);
        auto subSpr = ButtonSprite::create(isSub ? "Suscrito" : "Suscribirse", "bigFont.fnt", isSub ? "GJ_button_04.png" : "GJ_button_05.png", 0.65f);
        subSpr->setScale(0.75f);
        auto subBtn = CCMenuItemSpriteExtra::create(subSpr, this, menu_selector(InGamePlayerPopup::onToggleSub));
        subBtn->setPosition({winSize.width / 2.f + 75.f, 24.f});
        menu->addChild(subBtn);

        this->launchInGameEmbed();
        return true;
    }

    void launchInGameEmbed() {
        std::string embedUrl = fmt::format("https://www.youtube-nocookie.com/embed/{}?autoplay=1&rel=0", m_video.id);
        bool externalOnly = Mod::get()->getSavedValue<bool>("force_external_browser", false);

        if (externalOnly) {
            web::openLinkInBrowser(fmt::format("https://www.youtube.com/watch?v={}", m_video.id));
            if (auto lbl = typeinfo_cast<CCLabelBMFont*>(m_mainLayer->getChildByID("player-status"_spr))) {
                lbl->setString("Abierto en navegador externo");
            }
            return;
        }

#ifdef GEODE_IS_WINDOWS
        std::string cmd = fmt::format("--app=\"{}\" --window-size=960,540", embedUrl);
        HINSTANCE res = ShellExecuteA(nullptr, "open", "msedge.exe", cmd.c_str(), nullptr, SW_SHOWNORMAL);
        if (reinterpret_cast<intptr_t>(res) <= 32) {
            ShellExecuteA(nullptr, "open", "chrome.exe", cmd.c_str(), nullptr, SW_SHOWNORMAL);
        }
        if (auto lbl = typeinfo_cast<CCLabelBMFont*>(m_mainLayer->getChildByID("player-status"_spr))) {
            lbl->setString("Reproduciendo en ventana acoplada");
        }
#else
        web::openLinkInBrowser(embedUrl);
        if (auto lbl = typeinfo_cast<CCLabelBMFont*>(m_mainLayer->getChildByID("player-status"_spr))) {
            lbl->setString("Reproduciendo video...");
        }
#endif
    }

    void onOpenExternal(CCObject*) {
        web::openLinkInBrowser(fmt::format("https://www.youtube.com/watch?v={}", m_video.id));
    }

    void onToggleSub(CCObject*) {
        if (m_video.gdAccountID == 0) return;
        std::string key = fmt::format("sub_{}", m_video.gdAccountID);
        bool cur = Mod::get()->getSavedValue<bool>(key, false);
        Mod::get()->setSavedValue(key, !cur);
        FLAlertLayer::create(
            "GeoTube",
            !cur ? "Suscrito gratis a este canal." : "Suscripcion cancelada.",
            "OK"
        )->show();
    }

public:
    static InGamePlayerPopup* create(VideoItem video) {
        auto ret = new InGamePlayerPopup();
        if (ret && ret->init(video)) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};

class SettingsPopup : public geode::Popup {
protected:
    bool init() {
        if (!Popup::init(340.f, 220.f)) return false;
        this->setTitle("Ajustes de GeoTube");

        auto winSize = m_mainLayer->getContentSize();
        auto menu = CCMenu::create();
        menu->setPosition({0.f, 0.f});
        m_mainLayer->addChild(menu);

        bool extMode = Mod::get()->getSavedValue<bool>("force_external_browser", false);
        auto modeLbl = CCLabelBMFont::create("Modo de reproduccion:", "bigFont.fnt");
        modeLbl->setScale(0.35f);
        modeLbl->setPosition({winSize.width / 2.f, 150.f});
        m_mainLayer->addChild(modeLbl);

        auto modeSpr = ButtonSprite::create(
            extMode ? "Navegador Completo" : "Reproductor Acoplado (App)",
            "goldFont.fnt",
            "GJ_button_01.png",
            0.7f
        );
        modeSpr->setScale(0.75f);
        auto modeBtn = CCMenuItemSpriteExtra::create(modeSpr, this, menu_selector(SettingsPopup::onToggleMode));
        modeBtn->setPosition({winSize.width / 2.f, 122.f});
        menu->addChild(modeBtn);

        auto ratingInfo = CCLabelBMFont::create("Clasificacion: 100% 0+ Familiar (Censura activa)", "chatFont.fnt");
        ratingInfo->setScale(0.7f);
        ratingInfo->setColor({120, 255, 140});
        ratingInfo->setPosition({winSize.width / 2.f, 82.f});
        m_mainLayer->addChild(ratingInfo);

        auto verInfo = CCLabelBMFont::create("GeoTube v1.0.2 by Gael7Soy | Sin anuncios", "chatFont.fnt");
        verInfo->setScale(0.65f);
        verInfo->setColor({180, 180, 190});
        verInfo->setPosition({winSize.width / 2.f, 56.f});
        m_mainLayer->addChild(verInfo);

        return true;
    }

    void onToggleMode(CCObject*) {
        bool cur = Mod::get()->getSavedValue<bool>("force_external_browser", false);
        Mod::get()->setSavedValue("force_external_browser", !cur);
        this->onClose(nullptr);
        SettingsPopup::create()->show();
    }

public:
    static SettingsPopup* create() {
        auto ret = new SettingsPopup();
        if (ret && ret->init()) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};

class GeoTubeLayer : public CCLayer {
protected:
    std::vector<VideoItem> m_allVideos;
    std::map<int, ChannelInfo> m_channels;
    std::string m_selectedCategory = "all";
    std::string m_selectedLang = "all";
    std::string m_searchQuery = "";
    int m_filterAccountID = 0;

    CCMenu* m_topTabsMenu = nullptr;
    ScrollLayer* m_scrollLayer = nullptr;
    CCLabelBMFont* m_statusLabel = nullptr;
    TextInput* m_searchInput = nullptr;

    async::TaskHolder<web::WebResponse> m_jsonListener;
    std::vector<std::shared_ptr<async::TaskHolder<web::WebResponse>>> m_thumbListeners;

    bool init() override {
        if (!CCLayer::init()) return false;

        auto winSize = CCDirector::sharedDirector()->getWinSize();

        auto bg = CCLayerColor::create({0, 0, 0, 255}, winSize.width, winSize.height);
        this->addChild(bg, -10);

        auto topBar = CCLayerColor::create({18, 18, 22, 255}, winSize.width, 38.f);
        topBar->setPosition({0.f, winSize.height - 38.f});
        this->addChild(topBar, 1);

        auto topMenu = CCMenu::create();
        topMenu->setPosition({0.f, 0.f});
        this->addChild(topMenu, 5);

        auto backSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
        backSpr->setScale(0.75f);
        auto backBtn = CCMenuItemSpriteExtra::create(backSpr, this, menu_selector(GeoTubeLayer::onBack));
        backBtn->setPosition({22.f, winSize.height - 19.f});
        topMenu->addChild(backBtn);

        if (auto logoSpr = CCSprite::create("logo.png"_spr)) {
            logoSpr->setScale(0.085f);
            logoSpr->setPosition({48.f, winSize.height - 19.f});
            this->addChild(logoSpr, 5);
        }

        auto titleLbl = CCLabelBMFont::create("GeoTube", "bigFont.fnt");
        titleLbl->setScale(0.5f);
        titleLbl->setAnchorPoint({0.f, 0.5f});
        titleLbl->setPosition({66.f, winSize.height - 19.f});
        this->addChild(titleLbl, 5);

        m_searchInput = TextInput::create(165.f, "Buscar videos o canal...", "chatFont.fnt");
        m_searchInput->setPosition({winSize.width / 2.f + 15.f, winSize.height - 19.f});
        m_searchInput->setScale(0.85f);
        m_searchInput->setCallback([this](std::string const& text) {
            m_searchQuery = toLowerASCII(text);
            this->rebuildFeed();
        });
        this->addChild(m_searchInput, 6);

        auto reloadSpr = CCSprite::createWithSpriteFrameName("GJ_updateBtn_001.png");
        reloadSpr->setScale(0.55f);
        auto reloadBtn = CCMenuItemSpriteExtra::create(reloadSpr, this, menu_selector(GeoTubeLayer::onReload));
        reloadBtn->setPosition({winSize.width - 52.f, winSize.height - 19.f});
        topMenu->addChild(reloadBtn);

        auto gearSpr = CCSprite::createWithSpriteFrameName("GJ_optionsBtn_001.png");
        gearSpr->setScale(0.55f);
        auto gearBtn = CCMenuItemSpriteExtra::create(gearSpr, this, menu_selector(GeoTubeLayer::onSettings));
        gearBtn->setPosition({winSize.width - 22.f, winSize.height - 19.f});
        topMenu->addChild(gearBtn);

        auto filterBar = CCLayerColor::create({12, 12, 15, 255}, winSize.width, 30.f);
        filterBar->setPosition({0.f, winSize.height - 68.f});
        this->addChild(filterBar, 1);

        m_topTabsMenu = CCMenu::create();
        m_topTabsMenu->setPosition({0.f, 0.f});
        this->addChild(m_topTabsMenu, 5);
        this->rebuildFilterTabs();

        float feedTop = winSize.height - 72.f;
        float feedBottom = 38.f;
        float feedHeight = feedTop - feedBottom;

        m_scrollLayer = ScrollLayer::create({winSize.width - 20.f, feedHeight});
        m_scrollLayer->setPosition({10.f, feedBottom});
        this->addChild(m_scrollLayer, 2);

        m_statusLabel = CCLabelBMFont::create("Cargando catalogo...", "bigFont.fnt");
        m_statusLabel->setScale(0.45f);
        m_statusLabel->setPosition({winSize.width / 2.f, winSize.height / 2.f});
        this->addChild(m_statusLabel, 5);

        auto bottomBar = CCLayerColor::create({18, 18, 22, 255}, winSize.width, 34.f);
        bottomBar->setPosition({0.f, 0.f});
        this->addChild(bottomBar, 1);

        auto gm = GameManager::sharedState();
        std::string userName = gm ? gm->m_playerName : "Player";
        int accID = GJAccountManager::sharedState() ? GJAccountManager::sharedState()->m_accountID : 0;

        auto playerIcon = SimplePlayer::create(gm ? gm->getPlayerFrame() : 1);
        if (gm) {
            playerIcon->setColor(gm->colorForIdx(gm->getPlayerColor()));
            playerIcon->setSecondColor(gm->colorForIdx(gm->getPlayerColor2()));
        }
        playerIcon->setScale(0.65f);
        playerIcon->setPosition({22.f, 17.f});
        this->addChild(playerIcon, 5);

        auto accLbl = CCLabelBMFont::create(
            fmt::format("{} (ID: {})", cleanForBMFont(userName), accID).c_str(),
            "goldFont.fnt"
        );
        accLbl->setScale(0.45f);
        accLbl->setAnchorPoint({0.f, 0.5f});
        accLbl->setPosition({40.f, 17.f});
        this->addChild(accLbl, 5);

        auto infoLbl = CCLabelBMFont::create("GeoTube v1.0.2 | 0+ Familiar | Sin anuncios", "chatFont.fnt");
        infoLbl->setScale(0.55f);
        infoLbl->setAnchorPoint({1.f, 0.5f});
        infoLbl->setColor({170, 170, 180});
        infoLbl->setPosition({winSize.width - 14.f, 17.f});
        this->addChild(infoLbl, 5);

        this->setKeypadEnabled(true);
        this->fetchCatalog();
        return true;
    }

    void rebuildFilterTabs() {
        if (!m_topTabsMenu) return;
        m_topTabsMenu->removeAllChildren();

        auto winSize = CCDirector::sharedDirector()->getWinSize();
        float y = winSize.height - 53.f;

        auto addTab = [&](std::string const& label, float x, bool active, SEL_MenuHandler cb) {
            auto spr = ButtonSprite::create(
                label.c_str(),
                "bigFont.fnt",
                active ? "GJ_button_05.png" : "GJ_button_04.png",
                0.55f
            );
            spr->setScale(0.52f);
            auto btn = CCMenuItemSpriteExtra::create(spr, this, cb);
            btn->setPosition({x, y});
            m_topTabsMenu->addChild(btn);
        };

        addTab("Todo", 42.f, m_selectedCategory == "all", menu_selector(GeoTubeLayer::onCatAll));
        addTab("Videos", 104.f, m_selectedCategory == "video", menu_selector(GeoTubeLayer::onCatVideos));
        addTab("Showcase", 176.f, m_selectedCategory == "showcase", menu_selector(GeoTubeLayer::onCatShowcase));
        addTab("Noticias", 252.f, m_selectedCategory == "news", menu_selector(GeoTubeLayer::onCatNews));

        float rightX = winSize.width - 42.f;
        addTab("English", rightX, m_selectedLang == "en", menu_selector(GeoTubeLayer::onLangEn));
        addTab("Espanol", rightX - 68.f, m_selectedLang == "es", menu_selector(GeoTubeLayer::onLangEs));
        addTab("Idiomas", rightX - 136.f, m_selectedLang == "all", menu_selector(GeoTubeLayer::onLangAll));
    }

    void onCatAll(CCObject*) { m_selectedCategory = "all"; m_filterAccountID = 0; rebuildFilterTabs(); rebuildFeed(); }
    void onCatVideos(CCObject*) { m_selectedCategory = "video"; m_filterAccountID = 0; rebuildFilterTabs(); rebuildFeed(); }
    void onCatShowcase(CCObject*) { m_selectedCategory = "showcase"; m_filterAccountID = 0; rebuildFilterTabs(); rebuildFeed(); }
    void onCatNews(CCObject*) { m_selectedCategory = "news"; m_filterAccountID = 0; rebuildFilterTabs(); rebuildFeed(); }

    void onLangAll(CCObject*) { m_selectedLang = "all"; rebuildFilterTabs(); rebuildFeed(); }
    void onLangEs(CCObject*) { m_selectedLang = "es"; rebuildFilterTabs(); rebuildFeed(); }
    void onLangEn(CCObject*) { m_selectedLang = "en"; rebuildFilterTabs(); rebuildFeed(); }

    void onReload(CCObject*) { this->fetchCatalog(); }
    void onSettings(CCObject*) { SettingsPopup::create()->show(); }

    void fetchCatalog() {
        if (m_statusLabel) {
            m_statusLabel->setVisible(true);
            m_statusLabel->setString("Descargando videos...");
        }

        auto req = web::WebRequest();
        m_jsonListener.spawn(
            req.get("https://raw.githubusercontent.com/gael2ian2-blip/GeoTube/main/videos.json"),
            [this](web::WebResponse res) {
                if (!res.ok()) {
                    if (m_statusLabel) {
                        m_statusLabel->setString("Error de red al cargar videos.json");
                    }
                    return;
                }
                auto jsonRes = res.json();
                if (!jsonRes) {
                    if (m_statusLabel) {
                        m_statusLabel->setString("Error de formato en videos.json");
                    }
                    return;
                }
                this->parseCatalog(jsonRes.unwrap());
            }
        );
    }

    void parseCatalog(matjson::Value const& root) {
        m_allVideos.clear();
        m_channels.clear();

        if (root.contains("channels") && root["channels"].isObject()) {
            for (auto const& [k, v] : root["channels"]) {
                ChannelInfo ch;
                ch.author = v["author"].asString().unwrapOr("Creador");
                ch.ytHandle = v["ytHandle"].asString().unwrapOr("");
                ch.gdAccount = v["gdAccount"].asString().unwrapOr("");
                ch.gdAccountID = static_cast<int>(v["gdAccountID"].asInt().unwrapOr(0));
                ch.avatar = v["avatar"].asString().unwrapOr("");
                ch.banner = v["banner"].asString().unwrapOr("");
                if (ch.gdAccountID > 0) {
                    m_channels[ch.gdAccountID] = ch;
                }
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
                v.hype = static_cast<int>(item["hype"].asInt().unwrapOr(0));

                if (v.gdAccountID > 0 && m_channels.count(v.gdAccountID)) {
                    auto const& ch = m_channels[v.gdAccountID];
                    v.author = ch.author;
                    v.ytHandle = ch.ytHandle;
                    v.gdAccount = ch.gdAccount;
                } else {
                    v.author = item["author"].asString().unwrapOr("Comunidad GD");
                    v.ytHandle = item["ytHandle"].asString().unwrapOr("");
                    v.gdAccount = item["gdAccount"].asString().unwrapOr("");
                }

                if (!v.id.empty()) {
                    m_allVideos.push_back(v);
                }
            }
        }

        std::stable_sort(m_allVideos.begin(), m_allVideos.end(), [](VideoItem const& a, VideoItem const& b) {
            bool aComm = (a.source == "community");
            bool bComm = (b.source == "community");
            if (aComm != bComm) return aComm > bComm;
            return a.hype > b.hype;
        });

        this->rebuildFeed();
    }

    void rebuildFeed() {
        if (!m_scrollLayer) return;
        m_scrollLayer->m_contentLayer->removeAllChildren();
        m_thumbListeners.clear();

        std::vector<VideoItem> filtered;
        for (auto const& v : m_allVideos) {
            if (m_selectedCategory != "all" && v.category != m_selectedCategory) continue;
            if (m_selectedLang != "all" && v.lang != m_selectedLang) continue;
            if (m_filterAccountID > 0 && v.gdAccountID != m_filterAccountID) continue;
            if (!m_searchQuery.empty()) {
                std::string hay = toLowerASCII(v.title + " " + v.author + " " + v.gdAccount);
                if (hay.find(m_searchQuery) == std::string::npos) continue;
            }
            filtered.push_back(v);
        }

        if (filtered.empty()) {
            if (m_statusLabel) {
                m_statusLabel->setVisible(true);
                m_statusLabel->setString("No hay videos con este filtro");
            }
            m_scrollLayer->m_contentLayer->setContentSize(m_scrollLayer->getContentSize());
            return;
        }

        if (m_statusLabel) m_statusLabel->setVisible(false);

        float scrollW = m_scrollLayer->getContentSize().width;
        float scrollH = m_scrollLayer->getContentSize().height;
        float cardH = 66.f;
        float spacing = 6.f;
        float totalH = std::max(scrollH, static_cast<float>(filtered.size()) * (cardH + spacing) + 10.f);

        m_scrollLayer->m_contentLayer->setContentSize({scrollW, totalH});

        auto cardMenu = CCMenu::create();
        cardMenu->setPosition({0.f, 0.f});
        m_scrollLayer->m_contentLayer->addChild(cardMenu, 5);

        for (size_t i = 0; i < filtered.size(); ++i) {
            auto const& v = filtered[i];
            float y = totalH - 8.f - (static_cast<float>(i) + 0.5f) * (cardH + spacing);

            auto cardBg = CCLayerColor::create({22, 22, 28, 255}, scrollW - 8.f, cardH);
            cardBg->setPosition({4.f, y - cardH / 2.f});
            m_scrollLayer->m_contentLayer->addChild(cardBg, 1);

            auto thumbHolder = CCLayerColor::create({38, 38, 46, 255}, 102.f, 56.f);
            thumbHolder->setPosition({10.f, y - 28.f});
            m_scrollLayer->m_contentLayer->addChild(thumbHolder, 2);

            auto durBg = CCLayerColor::create({0, 0, 0, 215}, 32.f, 12.f);
            durBg->setPosition({78.f, y - 26.f});
            m_scrollLayer->m_contentLayer->addChild(durBg, 4);

            auto durLbl = CCLabelBMFont::create(v.duration.c_str(), "chatFont.fnt");
            durLbl->setScale(0.48f);
            durLbl->setPosition({94.f, y - 20.f});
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
                            spr->setScaleX(102.f / spr->getContentSize().width);
                            spr->setScaleY(56.f / spr->getContentSize().height);
                            spr->setPosition({51.f, 28.f});
                            thumbHolder->addChild(spr);
                        }
                        tex->release();
                    }
                }
                img->release();
            });

            std::string cleanTitle = cleanForBMFont(v.title);
            if (cleanTitle.size() > 54) {
                cleanTitle = cleanTitle.substr(0, 51) + "...";
            }
            auto titleLbl = CCLabelBMFont::create(cleanTitle.c_str(), "bigFont.fnt");
            titleLbl->setScale(0.36f);
            titleLbl->setAnchorPoint({0.f, 0.5f});
            titleLbl->setPosition({120.f, y + 14.f});
            m_scrollLayer->m_contentLayer->addChild(titleLbl, 3);

            std::string catTag = (v.category == "news") ? "NOTICIAS" : (v.category == "showcase" ? "SHOWCASE" : "VIDEO");
            std::string langTag = (v.lang == "en") ? "EN" : "ES";
            auto metaLbl = CCLabelBMFont::create(
                fmt::format("{}  |  {}  |  {}", cleanForBMFont(v.author), catTag, langTag).c_str(),
                "goldFont.fnt"
            );
            metaLbl->setScale(0.42f);
            metaLbl->setAnchorPoint({0.f, 0.5f});
            metaLbl->setPosition({120.f, y - 10.f});
            m_scrollLayer->m_contentLayer->addChild(metaLbl, 3);

            auto rateBg = CCLayerColor::create({30, 160, 75, 255}, 24.f, 13.f);
            rateBg->setPosition({scrollW - 36.f, y - cardH / 2.f + 5.f});
            m_scrollLayer->m_contentLayer->addChild(rateBg, 3);

            auto rateLbl = CCLabelBMFont::create(v.rating.c_str(), "bigFont.fnt");
            rateLbl->setScale(0.28f);
            rateLbl->setPosition({scrollW - 24.f, y - cardH / 2.f + 11.5f});
            m_scrollLayer->m_contentLayer->addChild(rateLbl, 4);

            auto playSpr = ButtonSprite::create("Ver", "bigFont.fnt", "GJ_button_01.png", 0.6f);
            playSpr->setScale(0.62f);
            auto playBtn = CCMenuItemSpriteExtra::create(playSpr, this, menu_selector(GeoTubeLayer::onWatchVideo));
            playBtn->setTag(static_cast<int>(i));
            playBtn->setUserObject("video_id"_spr, CCString::create(v.id));
            playBtn->setPosition({scrollW - 34.f, y + 8.f});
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
                InGamePlayerPopup::create(v)->show();
                break;
            }
        }
    }

    void onBack(CCObject*) {
        CCDirector::sharedDirector()->popSceneWithTransition(0.3f, PopTransition::kPopTransitionFade);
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
            CCTransitionFade::create(0.3f, GeoTubeLayer::scene())
        );
    }
};
