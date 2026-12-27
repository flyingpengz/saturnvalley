/* See sdl2_setup.h. Runs before any game data exists, so it draws its own
 * background and uses Dear ImGui's built-in font. On Linux it lists folders
 * itself instead of calling a desktop file dialog, so a controller is enough
 * (Steam Deck in Game Mode has no such dialog). */
#if !defined(_WIN32) && !defined(__ANDROID__) && defined(EB_RUNTIME_ASSETS)

#include "sdl2_setup.h"

extern "C" {
#include "sdl2_bindings.h"
}

#include "imgui.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_sdlrenderer2.h"

#include <SDL.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <string>
#include <vector>

namespace {

constexpr Sint64 ROM_SIZE = 0x300000, COPIER_HEADER = 0x200, ZIP_MAX = 0x310000;
const ImU32 GOLD = IM_COL32(255, 226, 134, 255);

struct Job {
    const SetupRequest *request = nullptr;
    std::string rom;
    SDL_atomic_t done{};
};

int SDLCALL worker(void *arg) {
    Job *job = static_cast<Job *>(arg);
    const bool ok = job->request->build(job->request->arg, job->rom.c_str());
    SDL_AtomicSet(&job->done, 1);
    return ok;
}

bool has_ext(const std::string &name, const char *ext) {
    return name.size() > 4 && !SDL_strcasecmp(name.c_str() + name.size() - 4, ext);
}

bool is_rom_name(const std::string &name) {
    return has_ext(name, ".sfc") || has_ext(name, ".smc");
}

bool is_dir(const std::string &path) {
    struct stat st;
    return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool is_rom_size(const char *path) {
    SDL_RWops *file = SDL_RWFromFile(path, "rb");
    if (!file) return false;
    const Sint64 size = SDL_RWsize(file);
    SDL_RWclose(file);
    if (has_ext(path, ".zip")) return size > 0 && size <= ZIP_MAX;
    return size == ROM_SIZE || size == ROM_SIZE + COPIER_HEADER;
}

/* A night sky over three hills, in blocks like the main menu's */
void draw_background(float u, float t) {
    ImDrawList *dl = ImGui::GetBackgroundDrawList();
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    static const ImU32 sky[] = {
        IM_COL32(22, 20, 56, 255),  IM_COL32(32, 25, 73, 255),   IM_COL32(48, 32, 95, 255),
        IM_COL32(71, 41, 116, 255), IM_COL32(101, 57, 132, 255), IM_COL32(152, 72, 137, 255),
    };
    const float band = size.y / SDL_arraysize(sky);
    for (int i = 0; i < (int)SDL_arraysize(sky); ++i)
        dl->AddRectFilled(ImVec2(0, i * band), ImVec2(size.x, (i + 1) * band), sky[i]);
    for (int i = 1; i < 70; ++i) {
        const float x = SDL_floorf(size.x * ((i * 73) % 109) / 109), y = SDL_floorf(size.y * .5f * ((i * i * 17) % 113) / 113);
        const int alpha = 90 + (int)(140 * (.5f + .5f * SDL_sinf(i * 2.4f + t)));
        dl->AddRectFilled(ImVec2(x, y), ImVec2(x + u, y + u), IM_COL32(255, 240, 214, alpha));
    }
    static const struct { ImU32 color; int base, rise, width; } hills[] = {
        {IM_COL32(100, 53, 119, 255), 100, 30, 64},
        {IM_COL32(54, 41, 89, 255), 70, 24, 46},
        {IM_COL32(22, 22, 50, 255), 36, 22, 52},
    };
    for (const auto &hill : hills)
        for (int i = 0; i * 4 * u < size.x; ++i) {
            const int slope = SDL_abs((i * 4 + hill.base) % (hill.width * 2) - hill.width) * hill.rise / hill.width;
            dl->AddRectFilled(ImVec2(i * 4 * u, size.y - (hill.base + slope / 2 * 2) * u),
                              ImVec2((i + 1) * 4 * u, size.y), hill.color);
        }
}

void centred(const char *text, ImU32 color) {
    const float width = ImGui::CalcTextSize(text).x;
    ImGui::SetCursorPosX(SDL_max(0.f, SDL_floorf((ImGui::GetWindowWidth() - width) / 2)));
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    ImGui::TextUnformatted(text);
    ImGui::PopStyleColor();
}

class Screen {
public:
    Screen(const SetupRequest *req, SDL_Window *win, SDL_Renderer *ren) : window(win), renderer(ren) {
        job.request = req;
        if (req->rom) start(req->rom);
#ifndef __APPLE__
        const char *home = SDL_getenv("HOME");
        home_dir = home && *home ? home : "/";
        const std::string downloads = home_dir + "/Downloads";
        add_place("Home", home_dir);
        add_place("Downloads", downloads);
        /* The folder the AppImage is in */
        const char *image = SDL_getenv("APPIMAGE");
        if (image && *image == '/') add_place("App folder", parent(image));
        /* SD cards and USB drives: /run/media/USER, or /media/USER on Ubuntu */
        const char *user = SDL_getenv("USER");
        for (const char *root : {"/run/media/", "/media/"}) {
            if (user && *user && is_dir(root + std::string(user))) {
                add_place("Drives", root + std::string(user));
                break;
            }
        }
        open_dir(is_dir(downloads) ? downloads : home_dir);
#endif
    }

    SetupResult run() {
        const Uint32 begin = SDL_GetTicks();
        while (true) {
            const Uint32 now = SDL_GetTicks();
            SDL_Event e;
            while (SDL_PollEvent(&e))
                if (!handle(e) && !busy()) return SETUP_CLOSED;
            if (busy() && SDL_AtomicGet(&job.done)) {
                int ok = 0;
                SDL_WaitThread(thread, &ok);
                thread = nullptr;
                if (ok) return SETUP_DONE;
                error = "Setup failed. Is it an unmodified US ROM?";
                focus_list = true;
            }
            draw((now - begin) * .001f);
            if (leave) return SETUP_CLOSED;
            if (!picked.empty()) {
                const std::string rom = picked;
                picked.clear();
                start(rom);
            }
            const Uint32 spent = SDL_GetTicks() - now;
            if (spent < 16) SDL_Delay(16 - spent);
        }
    }

private:
    struct Entry { std::string name; bool dir = false; };
    struct Place { const char *label = nullptr; std::string path; };

    SDL_Window *window;
    SDL_Renderer *renderer;
    Job job{};
    SDL_Thread *thread = nullptr;
    const char *error = nullptr;
    std::string picked;
    bool leave = false;
    std::string home_dir, dir;
    std::vector<Entry> entries;
    std::vector<Place> places;
    bool focus_list = true;

    bool busy() const { return thread != nullptr; }

    void start(const std::string &rom) {
        if (!is_rom_size(rom.c_str())) {
            error = "That isn't an EarthBound .sfc, .smc or .zip file.";
            return;
        }
        job.rom = rom;
        SDL_AtomicSet(&job.done, 0);
        thread = SDL_CreateThread(worker, "Setup", &job);
        error = thread ? nullptr : "Could not start setup. Please try again.";
    }

    static std::string parent(const std::string &path) {
        const size_t slash = path.find_last_of('/');
        return slash == std::string::npos || slash == 0 ? "/" : path.substr(0, slash);
    }

    void add_place(const char *label, const std::string &path) {
        if (!is_dir(path)) return;
        if (std::any_of(places.begin(), places.end(), [&](const Place &p) { return p.path == path; })) return;
        places.push_back({label, path});
    }

    void open_dir(const std::string &path) {
        DIR *d = opendir(path.c_str());
        if (!d) {
            error = "That folder can't be opened.";
            return;
        }
        dir = path;
        entries.clear();
        while (const struct dirent *e = readdir(d)) {
            const std::string name = e->d_name;
            if (name[0] == '.') continue;
            const std::string full = (dir == "/" ? "" : dir) + "/" + name;
            const bool folder = is_dir(full);
            /* Only a .zip that could hold just the ROM: folders are full of others */
            if (folder || is_rom_name(name) || (has_ext(name, ".zip") && is_rom_size(full.c_str()))) entries.push_back({name, folder});
        }
        closedir(d);
        /* ROMs first, so a full Downloads folder doesn't bury them */
        std::sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) {
            return a.dir != b.dir ? b.dir : SDL_strcasecmp(a.name.c_str(), b.name.c_str()) < 0;
        });
        focus_list = true;
    }

    /* False when the player asks to close the window */
    bool handle(const SDL_Event &e) {
        ImGui_ImplSDL2_ProcessEvent(&e);
        switch (e.type) {
        case SDL_QUIT:
            return false;
        case SDL_WINDOWEVENT:
            return e.window.event != SDL_WINDOWEVENT_CLOSE;
        case SDL_DROPFILE:
            if (!busy()) picked = e.drop.file;
            SDL_free(e.drop.file);
            break;
        case SDL_CONTROLLERBUTTONDOWN:
            /* A is on the right on Nintendo pads */
            if (SDL_GameController *pad = SDL_GameControllerFromInstanceID(e.cbutton.which))
                ImGui::GetIO().ConfigNavSwapGamepadButtons = bindings_pad_style(pad) == PADSTYLE_NINTENDO;
            break;
        case SDL_KEYDOWN:
            if (e.key.keysym.sym == SDLK_ESCAPE && !e.key.repeat) return false;
            break;
        default:
            break;
        }
        return true;
    }

    void draw_picker(float u) {
#ifdef __APPLE__
        ImGui::Dummy(ImVec2(0, 26 * u));
        const ImVec2 size(170 * u, 26 * u);
        ImGui::SetCursorPosX((ImGui::GetWindowWidth() - size.x) / 2);
        const bool click = ImGui::Button("Select EarthBound ROM", size);
        ImGui::SetItemDefaultFocus();
        ImGui::Dummy(ImVec2(0, 8 * u));
        centred("Or drop the file onto this window", IM_COL32(200, 194, 236, 255));
        if (click) {
            char path[1024];
            if (setup_choose_rom(path, sizeof(path))) picked = path;
            SDL_RaiseWindow(window);
        }
#else
        std::string next;
        for (const Place &p : places) {
            if (ImGui::Button(p.label)) next = p.path;
            ImGui::SameLine();
        }
        ImGui::NewLine();
        ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(200, 194, 236, 255));
        ImGui::TextUnformatted(dir.c_str());
        ImGui::PopStyleColor();
        ImGui::BeginChild("files", ImVec2(0, -(ImGui::GetTextLineHeightWithSpacing() + 2 * u)),
                          ImGuiChildFlags_Borders | ImGuiChildFlags_NavFlattened);
        /* Mark the first entry (a ROM, if there is one), so Enter or A picks it */
        if (focus_list) {
            ImGui::SetScrollY(0);
            if (entries.empty()) ImGui::SetKeyboardFocusHere();
        }
        if (dir != "/" && ImGui::Selectable("[..] Up one folder")) next = parent(dir);
        bool any = false;
        for (size_t i = 0; i < entries.size(); ++i) {
            const Entry &entry = entries[i];
            const std::string path = (dir == "/" ? "" : dir) + "/" + entry.name;
            any |= !entry.dir;
            ImGui::PushID((int)i);
            if (!entry.dir) ImGui::PushStyleColor(ImGuiCol_Text, GOLD);
            if (focus_list && i == 0) ImGui::SetKeyboardFocusHere();
            /* The name is a label here, so "##" in it must not hide the rest */
            const ImVec2 at = ImGui::GetCursorScreenPos();
            if (ImGui::Selectable("##entry")) (entry.dir ? next : picked) = path;
            const std::string text = entry.dir ? "[" + entry.name + "]" : entry.name;
            ImGui::GetWindowDrawList()->AddText(at, ImGui::GetColorU32(ImGuiCol_Text), text.c_str());
            if (!entry.dir) ImGui::PopStyleColor();
            ImGui::PopID();
        }
        if (focus_list) ImGui::SetNavCursorVisible(true);
        focus_list = false;
        if (!any) ImGui::TextDisabled("No .sfc, .smc or zipped ROM in this folder");
        ImGui::EndChild();
        ImGui::TextDisabled("You can also drop the file onto this window");
        if (!next.empty()) {
            error = nullptr;
            open_dir(next);
        }
#endif
    }

    void draw(float t) {
        ImGui_ImplSDLRenderer2_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();
        const ImVec2 size = ImGui::GetIO().DisplaySize;
        /* Whole steps keep the bitmap font sharp */
        const float u = SDL_max(1.f, SDL_floorf(SDL_min(size.x / 400, size.y / 250)));
        ImGui::GetStyle().FontScaleMain = u;
        draw_background(u, t);

        const ImVec2 box(SDL_floorf(SDL_min(size.x - 16 * u, 460 * u)), SDL_floorf(SDL_min(size.y - 16 * u, 300 * u)));
        ImGui::SetNextWindowPos(ImVec2(SDL_floorf((size.x - box.x) / 2), SDL_floorf((size.y - box.y) / 2)));
        ImGui::SetNextWindowSize(box);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10 * u, 8 * u));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(5 * u, 2 * u));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(5 * u, 3 * u));
        ImGui::Begin("setup", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                           ImGuiWindowFlags_NoSavedSettings);
        centred(busy() ? "Preparing game data" : job.request->repair ? "SaturnValley: Setup & Repair" : "Welcome to SaturnValley", GOLD);
        if (busy()) {
            ImGui::Dummy(ImVec2(0, 30 * u));
            centred("Keep this window open.", IM_COL32_WHITE);
            centred("Setup can take a few minutes, once.", IM_COL32_WHITE);
            ImGui::Dummy(ImVec2(0, 12 * u));
            const ImVec2 bar(220 * u, 9 * u), at(SDL_floorf((size.x - bar.x) / 2), ImGui::GetCursorScreenPos().y);
            const float x = SDL_fabsf(SDL_fmodf(t * .5f, 2) - 1) * (bar.x - 40 * u);
            ImDrawList *dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled(at, ImVec2(at.x + bar.x, at.y + bar.y), IM_COL32(68, 57, 104, 255));
            dl->AddRectFilled(ImVec2(at.x + x, at.y), ImVec2(at.x + x + 40 * u, at.y + bar.y), GOLD);
        } else {
            centred(error ? error : "Choose your unmodified EarthBound (USA) ROM.",
                    error ? IM_COL32(255, 153, 149, 255) : IM_COL32_WHITE);
            centred("Your ROM and save files stay unchanged.", IM_COL32(200, 194, 236, 255));
            if (job.request->optional) {
                const char *skip = "Continue without setup";
                ImGui::SetCursorPosX((ImGui::GetWindowWidth() - ImGui::CalcTextSize(skip).x) / 2 - 5 * u);
                if (ImGui::Button(skip)) leave = true;
            }
            draw_picker(u);
        }
        ImGui::End();
        ImGui::PopStyleVar(3);
        ImGui::Render();
        SDL_RenderClear(renderer);
        ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), renderer);
        SDL_RenderPresent(renderer);
    }
};

} // namespace

SetupResult setup_screen(const SetupRequest *request) {
    SDL_SetHint(SDL_HINT_GAMECONTROLLER_USE_BUTTON_LABELS, "0"); /* as in the game */
    if (SDL_InitSubSystem(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0)
        return SETUP_UNAVAILABLE;
    SetupResult result = SETUP_UNAVAILABLE;
    SDL_Window *window = SDL_CreateWindow("SaturnValley Setup", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 800, 500,
                                          SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    SDL_Renderer *renderer = window ? SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED) : nullptr;
    if (window && !renderer) renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    if (renderer) {
        SDL_SetWindowMinimumSize(window, 400, 250);
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO &io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
        io.Fonts->AddFontDefaultBitmap();
        ImGui::StyleColorsDark();
        ImGuiStyle &style = ImGui::GetStyle();
        style.Colors[ImGuiCol_WindowBg] = ImVec4(.1f, .095f, .2f, .97f);
        style.Colors[ImGuiCol_Border] = ImVec4(1, .94f, .82f, 1);
        style.Colors[ImGuiCol_Button] = ImVec4(.3f, .22f, .46f, 1);
        style.Colors[ImGuiCol_ButtonHovered] = style.Colors[ImGuiCol_HeaderHovered] = ImVec4(.55f, .27f, .4f, 1);
        style.Colors[ImGuiCol_ButtonActive] = style.Colors[ImGuiCol_HeaderActive] = ImVec4(.67f, .33f, .38f, 1);
        style.Colors[ImGuiCol_NavCursor] = ImVec4(1, .89f, .53f, 1);
        style.WindowBorderSize = 2;
        if (ImGui_ImplSDL2_InitForSDLRenderer(window, renderer)) {
            if (ImGui_ImplSDLRenderer2_Init(renderer)) {
                ImGui_ImplSDL2_SetGamepadMode(ImGui_ImplSDL2_GamepadMode_AutoAll);
                result = Screen(request, window, renderer).run();
                ImGui_ImplSDLRenderer2_Shutdown();
            }
            ImGui_ImplSDL2_Shutdown();
        }
        ImGui::DestroyContext();
        SDL_DestroyRenderer(renderer);
    }
    if (window) SDL_DestroyWindow(window);
    SDL_QuitSubSystem(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER);
    return result;
}

#endif
