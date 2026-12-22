// Included by sdl2_menu.cpp to share the live menu font and window tiles.
namespace {
constexpr SettingId selector_options[] = {
    SETTING_REDUCE_SELECTOR_MOTION, SETTING_SELECTOR_CONTRAST,
    SETTING_STARTUP_JINGLE, SETTING_SELECTOR_SOUNDS
};

struct SelectorLayout {
    int rows, pitch;
    float scale, left, top;
    SelectorLayout(float w, float h, bool options) {
        rows = options ? IM_ARRAYSIZE(selector_options) + 1 : 5;
        pitch = 84 / rows;
        scale = SDL_min(w / 256.f, h / 224.f);
        if (scale >= 1) scale = SDL_floorf(scale);
        scale = SDL_max(.1f, scale);
        left = SDL_floorf(w / 2 - 128 * scale);
        top = SDL_floorf(h / 2 - 112 * scale);
    }
    ImVec2 at(float x, float y) const { return ImVec2(left + x * scale, top + y * scale); }
    int row_y(int row) const { return 136 - pitch * rows / 2 + pitch * row; }
    int hit(float x, float y) const {
        x = (x - left) / scale;
        y = (y - top) / scale;
        return x >= 30 && x < 226 && y >= row_y(0) && y < row_y(rows) ? int(y - row_y(0)) / pitch : -1;
    }
};

void selector_sky(ImDrawList *dl, const SelectorLayout &l, float t, float heat) {
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    const float u = l.scale;
    for (int y = 0; y < size.y / u; y += 2) {
        float wave = .5f + .5f * SDL_sinf(y * .065f + t + 2 * SDL_sinf(y * .04f - t * .5f));
        ImVec4 cool(.055f + .17f * wave, .047f + .07f * wave, .22f + .23f * wave, 1);
        ImVec4 warm(.31f + .38f * wave, .048f + .16f * wave, .12f + .05f * wave, 1);
        dl->AddRectFilled(ImVec2(0, y*u), ImVec2(size.x, (y+2)*u), ImGui::GetColorU32(mix(cool, warm, heat)));
    }
    const ImU32 gold = IM_COL32(255,211,110,255);
    auto star = [&](ImVec2 p, int r) {
        dl->AddRectFilled(ImVec2(p.x-r*u,p.y), ImVec2(p.x+(r+1)*u,p.y+u), gold);
        dl->AddRectFilled(ImVec2(p.x,p.y-r*u), ImVec2(p.x+u,p.y+(r+1)*u), IM_COL32_WHITE);
    };
    for (int i = 1; i < 108; ++i) {
        float x = SDL_floorf(size.x * ((i*73)%109)/109);
        float y = SDL_floorf(size.y * ((i*i*17)%113)/113);
        if (SDL_fabsf(x - size.x/2) < 112*u && y > l.top + 46*u) continue;
        star(ImVec2(x,y), SDL_sinf(i + t*2) > .91f);
    }
    float shoot = SDL_fmodf(t, 8.f) * 340 - 40;
    if (shoot > 0 && shoot < 320) {
        for (int i = 1; i < 24; ++i)
            dl->AddRectFilled(l.at(shoot-i, 12+(shoot-i)/4), l.at(shoot-i+1, 13+(shoot-i)/4),
                              IM_COL32(255,230,171,245-i*10));
        star(l.at(shoot,12+shoot/4), 1);
    }
    // OVERWORLD_SPRITE::MR_SATURN, full front-facing frame at 2x.
    OverworldPortrait sprite;
    if (read_overworld_portrait(171, &sprite)) {
        const int top = 25 - sprite.height + (int)SDL_roundf(SDL_sinf(t * 1.6f));
        ImU32 palette[16];
        for (int i = 1; i < 16; ++i)
            palette[i] = ImGui::GetColorU32(bgr555_to_float(sprite.palette[i]));
        for (int y = 0; y < sprite.height; ++y) {
            for (int x = 0; x < sprite.width; ++x) {
                int ink = sprite.indices[y][x];
                if (!ink) continue;
                int left = 128 - sprite.width + 2*x, up = top + 2*y;
                dl->AddRectFilled(l.at(left,up), l.at(left+2,up+2), palette[ink]);
            }
        }
    }
    for (int i = 0; i < 3; ++i) {
        float a = t + i*2.0944f;
        star(l.at(128+40*SDL_cosf(a),27+17*SDL_sinf(a)), 2);
    }
}

void selector_draw(int row, bool remember, bool options, bool rejected, bool available, bool native,
                   const char *prompt, float t, float heat, float fade) {
    ImGui_ImplSDLRenderer2_NewFrame();
    ImGui_ImplSDL2_NewFrame();
    ImGui::NewFrame();
    ImDrawList *dl = ImGui::GetBackgroundDrawList();
    ImVec2 size = ImGui::GetIO().DisplaySize;
    SelectorLayout l(size.x, size.y, options);
    const bool contrast = settings_get(SETTING_SELECTOR_CONTRAST);
    if (contrast)
        dl->AddRectFilled(ImVec2(0,0), size, IM_COL32_BLACK);
    else
        selector_sky(dl, l, t, heat);
    auto label = [&](const char *s, float x, float y, int height, ImU32 color) {
        float h = height * l.scale;
        float width = ImGui::GetFont()->CalcTextSizeA(h, FLT_MAX, 0, s).x;
        ImVec2 pos = l.at(x, y);
        pos.x = SDL_roundf(pos.x - width/2);
        dl->AddText(ImGui::GetFont(), h, pos, color, s);
    };
    const ImU32 gold = IM_COL32(255,226,134,255);
    const int title_y = contrast ? 24 : 47;
    label("SaturnValley",129,title_y+2,32,IM_COL32(46,12,66,255));
    label("SaturnValley",128,title_y,32,contrast ? IM_COL32_WHITE : gold);
    if (!contrast && t > 0) {
        float x = SDL_fmodf(t, 6.f)*130 - 50;
        dl->PushClipRect(l.at(x,title_y),l.at(x+11,title_y+32),true);
        label("SaturnValley",128,title_y,32,IM_COL32_WHITE);
        dl->PopClipRect();
    }
    label(options ? "Selector options" : "Choose your game",128,contrast ? 60 : 72,16,IM_COL32_WHITE);
    // Small pixel diamonds echo the PSI effects without adding another window.
    if (!contrast) {
        const int centers[] = {76, 180};
        for (int x : centers) {
            for (int dy = -3; dy <= 3; ++dy) {
                int w = 3 - SDL_abs(dy);
                dl->AddRectFilled(l.at(x-w,80+dy),l.at(x+w+1,81+dy),gold);
            }
            dl->AddRectFilled(l.at(x-1,79),l.at(x+2,82),IM_COL32(108,52,111,255));
        }
    }
    ImVec2 a = l.at(20,87), b = l.at(236,185);
    if (contrast)
        dl->AddRect(a,b,IM_COL32_WHITE,0.f,2*l.scale);
    else
        draw_window_frame(dl,a,b,SDL_max(.5f,l.scale/2));

    const ImU32 ink = contrast ? IM_COL32_WHITE : ImGui::GetColorU32(menu_theme().light);
    const char *games[] = {"EarthBound", available && !native ? "MaternalBound Redux (Preview)" : "MaternalBound Redux",
                           remember ? "Remember my choice: On" : "Remember my choice: Off", "Options",
                           "Quit Game"};
    for (int i = 0; i < l.rows; ++i) {
        int y = l.row_y(i);
        char text[64];
        if (options && i < IM_ARRAYSIZE(selector_options)) {
            SettingId id = selector_options[i];
            SDL_snprintf(text,sizeof(text),"%s: %s",settings_info(id)->label,settings_get(id) ? "On" : "Off");
        }
        const char *name = options ? (i == l.rows-1 ? "Back" : text) : games[i];
        if (row == i) {
            // Keep a hint of the battle background waves inside the selection.
            ImVec4 plum(.22f,.14f,.36f,1), berry(.39f,.12f,.21f,1);
            ImU32 fill = ImGui::GetColorU32(mix(plum, berry, heat));
            dl->AddRectFilled(l.at(30,y),l.at(226,y+l.pitch),contrast ? IM_COL32_WHITE : fill,2*l.scale);
            if (!contrast) {
                for (int dy = 1; dy < l.pitch-1; ++dy) {
                    int shift = (int)SDL_roundf(4 * SDL_sinf(dy*.35f + t));
                    for (int x = 40 + shift; x < 220; x += 20)
                        dl->AddRectFilled(l.at(x,y+dy),l.at(SDL_min(x+8,225),y+dy+1),IM_COL32(255,190,242,15));
                }
            }
        }
        label(name,128,y+(l.pitch-16)/2,16,row != i ? ink : contrast ? IM_COL32_BLACK : gold);
    }
    draw_game_arrow(dl, l.at(35, l.row_y(row) + (l.pitch-16)/2), l.scale,
                    contrast ? IM_COL32_BLACK : IM_COL32_WHITE,
                    contrast ? IM_COL32_BLACK : IM_COL32(166,141,213,255),
                    settings_get(SETTING_REDUCE_SELECTOR_MOTION));
    const char *status = options ? "Changes save automatically" :
                         rejected ? "Check Redux pack and launch paths" :
                         row == 2 ? "Change in F1 > Video" :
                         row == 1 && available ? (native ? "Redux story, maps and music" : "Update: EarthBound > F1 > States") :
                         row == 1 ? "Redux unavailable for this launch" :
                         row == 3 ? "Sound and accessibility" :
                         row == 4 ? "Close SaturnValley" : "Original EarthBound";
    label(status,128,186,16,contrast ? IM_COL32_WHITE : gold);
    label(prompt,128,201,16,IM_COL32_WHITE);
    if (fade > 0) dl->AddRectFilled(ImVec2(0,0),size,IM_COL32(0,0,0,int(fade*255)));
    ImGui::Render();
    ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), menu_renderer);
    SDL_RenderPresent(menu_renderer);
}
} // namespace

bool menu_choose_game(bool audio_ready, bool allow_redux, GameVariant *choice) {
    if (!ready) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "SaturnValley",
                                 "Could not initialize the game selector.", menu_window);
        return false;
    }
    if (!ImGui::GetIO().FontDefault && font_get_glyph(FONT_ID_NORMAL, 0))
        install_menu_font();
    apply_theme();
    const bool audible = audio_ready && settings_get(SETTING_MASTER_VOLUME) > 0;
    bool options = false, rejected = false;
    if (audible && settings_get(SETTING_STARTUP_JINGLE)) {
        platform_audio_selector_mix(true);
        change_music(MUSIC_NESSS_HOUSE);
    }
    const bool available = allow_redux && profile_redux_ready();
    const bool native = available && profile_redux_native();
    int row = game_variant == GAME_REDUX ? 1 : 0;
    bool remember = settings_get(SETTING_SKIP_SELECTOR);
    bool launching = false, stick = false;
    const Uint32 start = SDL_GetTicks();
    Uint32 selected = 0;
    float heat = 0, last = 0;
    const char *prompt = "Up / Down    Enter: Select";
    while (true) {
        int previous = row;
        int cue = 0;
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            input_handle_device_event(&e);
            ImGui_ImplSDL2_ProcessEvent(&e);
            if (e.type == SDL_QUIT || (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_CLOSE))
                return false;
            if (launching) continue;
            bool confirm = false, back = false;
            int move = 0;
            if (e.type == SDL_KEYDOWN && !e.key.repeat) {
                prompt = "Up / Down    Enter: Select";
                switch (e.key.keysym.sym) {
                case SDLK_ESCAPE: back = true; break;
                case SDLK_UP: move = -1; break;
                case SDLK_DOWN: move = 1; break;
                case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_x: case SDLK_SPACE: confirm = true; break;
                }
            } else if (e.type == SDL_CONTROLLERBUTTONDOWN || e.type == SDL_CONTROLLERAXISMOTION) {
                if (e.type == SDL_CONTROLLERAXISMOTION) {
                    if (e.caxis.axis != SDL_CONTROLLER_AXIS_LEFTY) continue;
                    if (SDL_abs(e.caxis.value) < 8000) stick = false;
                    if (stick || SDL_abs(e.caxis.value) < 16000) continue;
                    stick = true;
                    move = e.caxis.value < 0 ? -1 : 1;
                } else {
                    if (e.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_UP) move = -1;
                    if (e.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_DOWN) move = 1;
                    /* By label, as in the game: A confirms and B backs out,
                     * so on Nintendo pads A is the right button */
                    SDL_GameController *pad = SDL_GameControllerFromInstanceID(e.cbutton.which);
                    int padin = bindings_pad_input_from_sdl(e.cbutton.button,
                                                            pad ? bindings_pad_style(pad) : PADSTYLE_XBOX);
                    confirm = padin == SDL_CONTROLLER_BUTTON_A || padin == SDL_CONTROLLER_BUTTON_START;
                    back = padin == SDL_CONTROLLER_BUTTON_B;
                }
                prompt = "D-pad: Move    A: Select";
            } else if (e.type == SDL_MOUSEMOTION || (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT)) {
                int w, h;
                SDL_GetWindowSize(menu_window, &w, &h);
                bool click = e.type == SDL_MOUSEBUTTONDOWN;
                if (!click && !e.motion.xrel && !e.motion.yrel) continue;
                int hit = SelectorLayout(w,h,options).hit(click ? e.button.x : e.motion.x, click ? e.button.y : e.motion.y);
                if (hit < 0) continue;
                row = hit;
                prompt = "Click to select";
                confirm = click;
            }
            const int count = options ? IM_ARRAYSIZE(selector_options) + 1 : 5;
            row = (row + move + count) % count;
            /* Back goes to Quit Game first; only Back on Quit Game quits */
            if (back && !options) {
                if (row == 4) return false;
                row = 4;
                continue;
            }
            if (confirm && !options && row == 4) return false;
            if (row != 1 || options) rejected = false;
            if (options && (back || confirm)) {
                if (back || row == count-1) {
                    options = false;
                    row = 3;
                    cue = 2; // Soft horizontal cursor cue for Back.
                } else {
                    SettingId id = selector_options[row];
                    settings_set(id, !settings_get(id));
                    if (id == SETTING_STARTUP_JINGLE && audible) {
                        platform_audio_selector_mix(settings_get(id));
                        if (settings_get(id)) change_music(MUSIC_NESSS_HOUSE);
                        else stop_music();
                    }
                    cue = 122;
                }
                continue;
            }
            if (confirm && row == 3) {
                options = true;
                row = 0;
                cue = 1;
                continue;
            }
            if (confirm && row == 1) rejected = !available;
            // File select cursor, naming backspace, text input and confirm.
            if (confirm) cue = rejected ? 125 : row == 2 ? 122 : 1;
            if (confirm && row == 2) remember = !remember;
            if (confirm && (row == 0 || (row == 1 && available))) {
                *choice = row == 1 ? GAME_REDUX : GAME_EARTHBOUND;
                launching = true;
                selected = SDL_GetTicks();
            }
        }
        if (audible && settings_get(SETTING_SELECTOR_SOUNDS) && (cue || previous != row))
            play_sfx(cue ? cue : 3);
        if (audible)
            audio_process_sfx_queue();
        Uint32 now = SDL_GetTicks();
        float t = (now-start)*.001f;
        heat += ((!options && row == 1 ? 1.f : 0.f) - heat) * SDL_min(1.f, (t-last)*8);
        last = t;
        float fade = launching ? SDL_min(1.f,(now-selected)/250.f) : SDL_max(0.f,1.f-t*4);
        bool still = settings_get(SETTING_REDUCE_SELECTOR_MOTION);
        selector_draw(row, remember, options, rejected, available, native, prompt, still ? 0 : t,
                      still ? 0 : heat, still ? 0 : fade);
        if (launching && fade >= 1) break;
        Uint32 elapsed = SDL_GetTicks()-now;
        if (elapsed < 16) SDL_Delay(16-elapsed);
    }
    if (allow_redux) profile_remember(*choice, remember);
    if (*choice == game_variant)
        settings_set(SETTING_SKIP_SELECTOR, remember);
    if (hint_until) hint_until = SDL_GetTicks() + 8000;
    return true;
}
