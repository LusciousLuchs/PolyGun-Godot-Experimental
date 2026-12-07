// PolyGun - Report a problem (0.10.15, the owner's: "we need an issue reports tracker so I can see reports").
// The player writes what went wrong in the game; the game adds the version, the computer's details, where they were, the
// newest crash report, and saves the gun they had open. "Send it" copies the whole report to the clipboard and opens the
// owner's feedback form (a Google Form; the owner's: "just have it go to the responder link") to paste it into. "Or post
// it on GitHub" opens the game's GitHub Issues page with the report filled in, labelled by kind (.github/ISSUE_TEMPLATE).
// Nothing is sent by the game itself and no key is built in: the report is only what's shown.
// A copy of each report is kept in the Reports folder, and "Copy the report" puts it on the clipboard (for Discord).
#include "app/app.hpp"
#include "app/paths.hpp"
#include "app/settings.hpp"
#include "app/sysinfo.hpp"
#include "app/updater.hpp"
#include "app/usertex.hpp"
#include "app/audio.hpp"
#include "extras/IconsFontAwesome6.h"
#include "ui/ui.hpp"
#include "design.hpp"
#include "version.hpp"
#include "imgui.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace fs = std::filesystem;

namespace {
float S() { return CFG.uiScale; }
constexpr ImGuiWindowFlags PLAIN = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings;
// the owner's feedback form (its responder link, without the sharing extras)
constexpr const char* FORM_URL = "https://docs.google.com/forms/d/e/1FAIpQLScCMc72aASjKxAdNnalQEBBPOrT9VGG53W3jD2FV8z4dTmU0g/viewform";
constexpr size_t URL_MOST = 6000;   // a longer address can be cut off on the way to the browser: the rest goes on the clipboard

int gKind = 0;                        // 0 something's broken, 1 the game crashed, 2 an idea
char gTitle[160] = "";
char gWhat[4000] = "";
char gSteps[2500] = "";
bool gIncSystem = true, gIncGun = true, gIncCrash = true;
Screen gFrom = Screen::Menu;          // where the player was when they opened it
std::string gCrashFile, gCrashText;   // the newest crash report (if any)
int gSent = 0;                        // 0 writing, 1 sent (the browser opened), 2 saved only
std::string gSavedAt;                 // the report's file
bool gOverflow = false;               // the details didn't fit in the address: they're on the clipboard

const char* KIND_NAMES[3] = {"Something's broken", "The game crashed", "An idea"};
const char* KIND_TAGS[3] = {"Bug", "Crash", "Idea"};
const char* KIND_TEMPLATES[3] = {"player-report.md", "crash-report.md", "idea.md"};

std::string folderOr(const char* sub, const char* fallback) {
    std::string a = appFolder();
    return a.empty() ? std::string(fallback) : a + "/" + sub;
}
std::string reportsFolder() { return folderOr("Reports", "user/reports"); }
std::string crashesFolder() { return folderOr("Crashes", "user/crashes"); }

// The newest crash-*.txt in the Crashes folder ("" when there's none)
std::string newestCrash() {
    std::error_code ec;
    fs::path best;
    fs::file_time_type bestT{};
    for (fs::directory_iterator it(crashesFolder(), ec), end; !ec && it != end; it.increment(ec)) {
        const fs::path& p = it->path();
        std::string n = p.filename().string();
        if (n.rfind("crash-", 0) != 0 || p.extension() != ".txt") continue;
        auto t = fs::last_write_time(p, ec);
        if (ec) { ec.clear(); continue; }
        if (best.empty() || t > bestT) { best = p; bestT = t; }
    }
    return best.string();
}
std::string readSome(const std::string& path, size_t most) {
    std::ifstream f(path, std::ios::binary);
    std::string s((std::istreambuf_iterator<char>(f)), {});
    if (s.size() > most) s = s.substr(0, most) + "\n...(cut short)";
    return s;
}

const char* screenName(Screen s) {
    switch (s) {
    case Screen::Menu: return "Main menu";
    case Screen::Workshop: return A.mode == Mode::Test ? "Test bench" : "Designer";
    case Screen::MapEditor: return "Level editor";
    case Screen::Range: return "Firing range";
    case Screen::NpcEditor: return "NPC / character editor";
    case Screen::Career: return "Career";
    }
    return "?";
}
const char* systemName() {
#ifdef _WIN32
    return "Windows";
#elif defined(__APPLE__)
    return "macOS";
#else
    return "Linux";
#endif
}
bool gunMatters() { return gFrom == Screen::Workshop || gFrom == Screen::Range; }

// Percent-encoded for a web address's query (a space as +, as forms send it)
std::string enc(const std::string& s) {
    static const char* hex = "0123456789ABCDEF";
    std::string o;
    o.reserve(s.size() * 2);
    for (unsigned char c : s) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') o += (char)c;
        else if (c == ' ') o += '+';
        else { o += '%'; o += hex[c >> 4]; o += hex[c & 15]; }
    }
    return o;
}
std::string trimmed(const char* t) {
    std::string s = t;
    while (!s.empty() && std::isspace((unsigned char)s.back())) s.pop_back();
    size_t i = 0;
    while (i < s.size() && std::isspace((unsigned char)s[i])) i++;
    return s.substr(i);
}
std::string fence(const std::string& s) {   // a block of text shown as it is (any ``` in it can't end the block early)
    std::string t = s;
    for (size_t p; (p = t.find("```")) != std::string::npos;) t.replace(p, 3, "'''");
    return "```\n" + t + (t.empty() || t.back() == '\n' ? "" : "\n") + "```\n";
}

std::string titleText() {
    std::string t = trimmed(gTitle);
    if (t.empty()) {
        std::string w = trimmed(gWhat);
        size_t nl = w.find('\n');
        t = w.substr(0, std::min<size_t>(nl == std::string::npos ? w.size() : nl, 70));
    }
    if (t.empty()) t = KIND_NAMES[gKind];
    return std::string("[") + KIND_TAGS[gKind] + "] " + t;
}
// The main part: what the player wrote, and where they were
std::string mainPart(const std::string& gunFile) {
    std::ostringstream o;
    o << "**Kind:** " << KIND_NAMES[gKind] << "  \n";
    o << "**Version:** PolyGun " << version::full() << " on " << systemName() << "  \n";
    o << "**Where:** " << screenName(gFrom);
    if (gIncGun && gunMatters()) o << ", with the gun \"" << A.design.name << "\" (" << A.design.bodies.size() << " parts)";
    o << "\n\n";
    std::string w = trimmed(gWhat), st = trimmed(gSteps);
    o << (gKind == 2 ? "### The idea\n" : "### What happened\n") << (w.empty() ? "(not written)" : w) << "\n\n";
    if (!st.empty()) o << (gKind == 2 ? "### More about it\n" : "### How to make it happen\n") << st << "\n\n";
    if (!gunFile.empty()) o << "_The gun's blueprint is saved on the player's computer as `" << fs::path(gunFile).filename().string() << "` (in the game's Reports folder): drag it onto this page to attach it._\n\n";
    return o.str();
}
// The details the game adds
std::string detailsPart() {
    std::ostringstream o;
    if (gIncSystem) o << "<details><summary>Computer and game details</summary>\n\n" << fence(aboutText()) << "\n</details>\n\n";
    if (gIncCrash && !gCrashText.empty())
        o << "<details><summary>Crash report (" << fs::path(gCrashFile).filename().string() << ")</summary>\n\n" << fence(gCrashText) << "\n</details>\n\n";
    return o.str();
}

std::string stamp() {
    std::time_t now = std::time(nullptr);
    char b[32];
    std::strftime(b, sizeof b, "%Y%m%d-%H%M%S", std::localtime(&now));
    return b;
}
// Saves the report (and the gun, when it matters) in the Reports folder; returns the gun's file ("" if none)
std::string saveLocal(std::string& reportPath) {
    std::error_code ec;
    std::string dir = reportsFolder();
    fs::create_directories(dir, ec);
    std::string base = dir + "/report-" + stamp();
    std::string gun;
    if (gIncGun && gunMatters()) {
        gun = base + "-gun.json";
        std::ofstream g(gun, std::ios::binary);
        g << designToJson(A.design, true);
        if (!g) gun.clear();
    }
    reportPath = base + ".txt";
    std::ofstream f(reportPath, std::ios::binary);
    f << titleText() << "\n\n" << mainPart(gun) << detailsPart();
    if (!f) reportPath.clear();
    return gun;
}

int gWhere = 0;   // where it went: 1 the form, 2 GitHub

void sendForm() {
    std::string gun = saveLocal(gSavedAt);
    SetClipboardText((titleText() + "\n\n" + mainPart(gun) + detailsPart()).c_str());
    openWebPage(FORM_URL);
    gOverflow = false;
    gSent = 1; gWhere = 1;
}

void send() {
    std::string gun = saveLocal(gSavedAt);
    std::string main = mainPart(gun), details = detailsPart();
    std::string base = std::string("https://github.com/") + update::CODE_REPO + "/issues/new?template=" + KIND_TEMPLATES[gKind] + "&title=" + enc(titleText()) + "&body=";
    std::string url = base + enc(main + details);
    gOverflow = false;
    if (url.size() > URL_MOST) {   // too long for the address: the details go on the clipboard to paste in
        gOverflow = true;
        std::string note = "### Details\n_The game copied the rest (computer details, crash report) to the clipboard: paste it here with Ctrl+V._\n\n";
        url = base + enc(main + note);
        bool mainFits = url.size() <= URL_MOST;
        if (!mainFits) url = base + enc(main.substr(0, URL_MOST / 4) + "\n...(the whole report is on the clipboard: paste it here)\n");
        SetClipboardText((mainFits ? details : main + details).c_str());
    }
    openWebPage(url);
    gSent = 1; gWhere = 2;
}

void resetForm() {
    gTitle[0] = gWhat[0] = gSteps[0] = 0;
    gSent = 0; gWhere = 0;
    gSavedAt.clear();
    gOverflow = false;
}
}  // namespace

void openReport(int kind) {
    // (the owner's: "how about it just opens the link in their default browser") the form opens straight away; after a crash
    // its details go on the clipboard to paste in. The in-game report window below stays for later, unused for now.
    if (kind == 1) {
        std::string crash = newestCrash();
        std::string text = "PolyGun " + std::string(version::full()) + " on " + systemName() + "\n\n" + aboutText();
        if (!crash.empty()) text += "\n\nCrash report (" + fs::path(crash).filename().string() + "):\n" + readSome(crash, 3500);
        SetClipboardText(text.c_str());
        toast("The crash details are on your clipboard: paste them into the form (Ctrl+V).");
    }
    openWebPage(FORM_URL);
    if (true) return;
    if (A.showReport && gSent == 0 && gKind == kind) return;
    resetForm();
    gKind = std::clamp(kind, 0, 2);
    gFrom = A.screen;
    gCrashFile = newestCrash();
    gCrashText = gCrashFile.empty() ? "" : readSome(gCrashFile, 3500);
    gIncSystem = true;
    gIncGun = gunMatters();
    gIncCrash = kind == 1;
    A.showReport = true;
}

void reportWindow() {
    ImGui::GetBackgroundDrawList()->AddRectFilled({0, 0}, ImGui::GetIO().DisplaySize, IM_COL32(0, 0, 0, 140));
    float w = std::min(620 * S(), ImGui::GetIO().DisplaySize.x - 40 * S());
    ImGui::SetNextWindowPos({ImGui::GetIO().DisplaySize.x * 0.5f, ImGui::GetIO().DisplaySize.y * 0.5f}, ImGuiCond_Always, {0.5f, 0.5f});
    ImGui::SetNextWindowSize({w, 0});
    ImGui::Begin("##report", nullptr, PLAIN | ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::PushFont(gFontBold, 18.0f);
    ImGui::TextUnformatted(ICON_FA_BUG "  Report a problem");
    ImGui::PopFont();
    bool close = false;

    if (gSent) {
        ImGui::Dummy({0, 4 * S()});
        ImGui::PushTextWrapPos(0);
        if (gWhere == 1) {
            ImGui::TextUnformatted(ICON_FA_PAPER_PLANE "  Your browser should now show the feedback form.");
            ImGui::BulletText("Your report is on the clipboard: click in the form's box and press Ctrl+V, then Submit.");
            ImGui::BulletText("If it asks you to sign in to Google, do, and it opens the form.");
            if (gIncGun && gunMatters()) ImGui::BulletText("To include your gun, attach its file from the Reports folder (if the form takes files), or send it on the Discord.");
        } else {
            ImGui::TextUnformatted(ICON_FA_PAPER_PLANE "  Your browser should now show the report on the game's GitHub page.");
            ImGui::BulletText("Sign in (a GitHub account is free), check it, and press Create.");
            if (gOverflow) ImGui::BulletText("It was too long to fit: the rest is on your clipboard. Click in the box and press Ctrl+V.");
            if (gIncGun && gunMatters()) ImGui::BulletText("To include your gun, drag its file from the Reports folder onto the page.");
        }
        ImGui::TextDisabled("A copy was saved in the Reports folder.");
        ImGui::PopTextWrapPos();
        ImGui::Dummy({0, 6 * S()});
        float w3 = (ImGui::GetContentRegionAvail().x - 2 * ImGui::GetStyle().ItemSpacing.x) / 3;
        if (ImGui::Button("Open the Reports folder", {w3, 0})) openFolder(reportsFolder());
        ImGui::SameLine();
        if (ImGui::Button("Copy the report", {w3, 0})) {
            std::ifstream f(gSavedAt, std::ios::binary);
            std::string s((std::istreambuf_iterator<char>(f)), {});
            SetClipboardText(s.c_str());
            toast("Copied: paste it wherever you like.");
        }
        ImGui::SameLine();
        if (accentButton("Done", true, {w3, 0})) close = true;
    } else {
        ImGui::PushTextWrapPos(0);
        ImGui::TextDisabled("Tell the developer what went wrong (or what you'd like). The game adds its version and your computer's details.");
        ImGui::PopTextWrapPos();
        ImGui::Dummy({0, 4 * S()});
        float kw = (ImGui::GetContentRegionAvail().x - 2 * ImGui::GetStyle().ItemSpacing.x) / 3;
        const char* icons[3] = {ICON_FA_BUG, ICON_FA_TRIANGLE_EXCLAMATION, ICON_FA_LIGHTBULB};
        for (int k = 0; k < 3; k++) {
            if (k) ImGui::SameLine();
            char lab[64];
            std::snprintf(lab, sizeof lab, "%s  %s##kind%d", icons[k], KIND_NAMES[k], k);
            if (accentButton(lab, gKind == k, {kw, 30 * S()})) { gKind = k; if (k == 1) gIncCrash = true; }
        }
        ImGui::Dummy({0, 4 * S()});
        ImGui::TextUnformatted("In a few words");
        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextWithHint("##title", gKind == 2 ? "e.g. Folding stocks" : "e.g. The magazine falls through the gun", gTitle, sizeof gTitle);
        ImGui::TextUnformatted(gKind == 2 ? "The idea" : "What happened?");
        ImGui::InputTextMultiline("##what", gWhat, sizeof gWhat, {-1, 110 * S()});
        ImGui::TextUnformatted(gKind == 2 ? "More about it (if you like)" : "How do you make it happen? (if you know)");
        ImGui::InputTextMultiline("##steps", gSteps, sizeof gSteps, {-1, 80 * S()});
        ImGui::Dummy({0, 2 * S()});
        ImGui::Checkbox("My computer's details (graphics card, versions)", &gIncSystem);
        if (gunMatters()) {
            char lab[200];
            std::snprintf(lab, sizeof lab, "The gun I have open (\"%s\")", A.design.name.c_str());
            ImGui::Checkbox(lab, &gIncGun);
            if (tipHover()) ImGui::SetTooltip("Its blueprint is saved in the Reports folder, to drag onto the report.");
        }
        if (!gCrashFile.empty()) {
            std::error_code ec;
            auto age = fs::file_time_type::clock::now() - fs::last_write_time(gCrashFile, ec);
            long mins = ec ? -1 : (long)std::chrono::duration_cast<std::chrono::minutes>(age).count();
            char lab[160];
            if (mins < 0) std::snprintf(lab, sizeof lab, "The last crash report");
            else if (mins < 120) std::snprintf(lab, sizeof lab, "The last crash report (%ld minutes ago)", mins);
            else if (mins < 48 * 60) std::snprintf(lab, sizeof lab, "The last crash report (%ld hours ago)", mins / 60);
            else std::snprintf(lab, sizeof lab, "The last crash report (%ld days ago)", mins / 1440);
            ImGui::Checkbox(lab, &gIncCrash);
        }
        ImGui::Dummy({0, 6 * S()});
        bool empty = trimmed(gWhat).empty() && trimmed(gTitle).empty();
        float w2 = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2;
        ImGui::BeginDisabled(empty);
        if (accentButton(ICON_FA_PAPER_PLANE "  Send it", true, {w2, 34 * S()})) { uiTick(); sendForm(); }
        if (tipHover()) ImGui::SetTooltip(empty ? "Write what happened first." : "Copies your report and opens the feedback form in your browser: paste it in and press Submit.");
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel", {w2, 34 * S()})) close = true;
        ImGui::BeginDisabled(empty);
        if (ImGui::SmallButton(ICON_FA_CODE_BRANCH "  Or post it on GitHub")) { uiTick(); send(); }
        ImGui::EndDisabled();
        if (tipHover()) ImGui::SetTooltip("Opens the report on the game's GitHub page, filled in: sign in and press Create.");
        ImGui::SameLine();
        ImGui::TextDisabled("Nothing is sent until you submit it in your browser.");
    }
    if (IsKeyPressed(KEY_ESCAPE) && A.modalAtFrameStart && !ImGui::IsAnyItemActive()) close = true;
    ImGui::End();
    if (close) { uiTick(); A.showReport = false; resetForm(); }
}

// A card on the main menu when the game crashed last time (asked once per crash)
void crashNotice() {
    static int checked = 0;
    static std::string file;
    if (!checked) {
        checked = 1;
        file = newestCrash();
        std::string name = fs::path(file).filename().string();
        if (file.empty() || name == CFG.crashSeen) checked = 2;
        // a crash from before this feature existed (no record yet) is still offered once
    }
    if (checked != 1 || A.showReport) return;
    auto seen = [&] { checked = 2; CFG.crashSeen = fs::path(file).filename().string(); saveSettings(); };
    ImVec2 ds = ImGui::GetIO().DisplaySize;
    float w = 340 * S();
    ImGui::SetNextWindowPos({ds.x - 20 * S(), ds.y - 20 * S()}, ImGuiCond_Always, {1, 1});
    ImGui::SetNextWindowSize({w, 0});
    ImGui::Begin("##crashnotice", nullptr, PLAIN | ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::PushFont(gFontBold, 16.0f);
    ImGui::TextUnformatted(ICON_FA_TRIANGLE_EXCLAMATION "  The game closed unexpectedly");
    ImGui::PopFont();
    ImGui::PushTextWrapPos(0);
    ImGui::TextDisabled("It left a crash report. Sending it helps get it fixed.");
    ImGui::PopTextWrapPos();
    float w2 = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2;
    if (accentButton("Report it", true, {w2, 0})) { seen(); openReport(1); }
    ImGui::SameLine();
    if (ImGui::Button("Not now", {w2, 0})) seen();
    ImGui::End();
}
