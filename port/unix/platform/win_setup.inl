/* Standalone Win32 setup, before SDL video or any game assets are available. */
#include <shellapi.h>
#include <windowsx.h>

typedef struct {
    const char *base, *pack, *redux;
    bool redux_only, repair, manual, optional, busy, success, hover;
    const wchar_t *error;
    char rom[1024];
    Uint32 started;
    SDL_Thread *worker;
    SDL_atomic_t done;
} SetupWindow;

static void setup_rect(HDC dc, int x, int y, int w, int h, DWORD color) {
    RECT r = {x, y, x+w, y+h};
    SetDCBrushColor(dc, RGB(color >> 16, color >> 8, color));
    FillRect(dc, &r, GetStockObject(DC_BRUSH));
}

static void setup_text(HDC dc, int y, int height, DWORD color, const wchar_t *str) {
    HFONT font = CreateFontW(-height, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                            DEFAULT_PITCH, height > 40 ? L"Consolas" : L"Segoe UI");
    HGDIOBJ old = SelectObject(dc, font);
    SetTextColor(dc, RGB(color >> 16, color >> 8, color));
    RECT line = {0, y, 800, y+height*2};
    DrawTextW(dc, str, -1, &line, DT_CENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, old);
    DeleteObject(font);
}

static void setup_paint(HDC dc, SetupWindow *s) {
    int t = (SDL_GetTicks() - s->started) / 50;
    SetBkMode(dc, TRANSPARENT);
    static const DWORD sky[] = {0x161438,0x201949,0x30205f,0x472974,0x653984,0x984889,0xe07089,0xffac76};
    for (int i=0; i<8; i++) setup_rect(dc,0,i*40,800,40,sky[i]);
    for (int i=0; i<74; i++) {
        int x = (i*173 + t/5)%800, y = (i*i*17 + i*47)%235;
        setup_rect(dc,x,y,3,3,0xffdfb0);
        if ((i+t/9)%9 == 0) {
            setup_rect(dc,x-3,y,9,3,0xfff6cf);
            setup_rect(dc,x,y-3,3,9,0xfff6cf);
        }
    }
    // Stepped rings, a striped planet and three layers of the valley.
    for (int i=-19; i<=19; i++)
        setup_rect(dc,396+i*4,72-i,8,5,0xf79081);
    for (int i=-10; i<=10; i++) {
        int w = 0;
        while (w*w+i*i < 104) w++;
        setup_rect(dc,400-w*4,68+i*4,8*w,4,i < -4 ? 0xffeb9f : i < 2 ? 0xffb86e : 0xec7375);
    }
    for (int i=-19; i<=19; i++) setup_rect(dc,396+i*4,83-i-i*i/32,8,5,0xffeaca);
    for (int i=0; i<100; i++) {
        int y=214+4*abs(i%32-16);
        setup_rect(dc,i*8,y,8,500-y,0x643577);
        y=254+4*abs((i+5)%23-11);
        setup_rect(dc,i*8,y,8,500-y,0x362959);
        y=300+4*abs(i%26-13);
        setup_rect(dc,i*8,y,8,500-y,0x161632);
        if (i%5==0) for (int k=1;k<=5;k++)
            setup_rect(dc,i*8-k*4,y-54+k*10,8*k,11,0x161632);
    }
    setup_text(dc,122,68,0x291937,L"SaturnValley");
    setup_text(dc,117,68,0xffefb2,L"SaturnValley");
    setup_rect(dc,85,212,630,242,0x100e26);
    setup_rect(dc,89,216,622,234,0xffefd1);
    setup_rect(dc,93,220,614,226,0x191832);
    setup_text(dc,235,23,0xffbf81,s->busy ? L"Preparing game data" :
               s->repair ? L"Setup & Repair" : L"Welcome to SaturnValley");
    const wchar_t *line = s->busy ? L"Keep this window open. Setup can take a few minutes." :
        s->error ? s->error : s->manual ? L"Choose your US EarthBound ROM to rebuild game data." :
        s->repair ? L"Missing or outdated data. Select your US EarthBound ROM." :
        L"Choose an unmodified US EarthBound ROM (.sfc, .smc or .zip).";
    int n = (int)wcslen(line);
    if (!s->busy && !s->error && t*3 < n) n = t*3;
    wchar_t typed[128];
    memcpy(typed,line,n*sizeof(*line));
    typed[n]=0;
    setup_text(dc,278,18,s->error ? 0xff9995 : 0xfff5de,typed);
    setup_text(dc,305,17,0xc8c2ec,s->busy ? L"Building and checking files locally..." :
               L"Your ROM and save files stay unchanged.");
    if (s->busy) {
        setup_rect(dc,182,364,436,18,0x443968);
        setup_rect(dc,182+abs(t*6%712-356),364,80,18,0xffcc81);
    } else {
        setup_rect(dc,222,353,356,48,0xab5362);
        setup_rect(dc,222,349,356,48,s->hover ? 0xffedb3 : 0xffc87d);
        setup_text(dc,359,21,0x211832,L"Select EarthBound ROM");
        setup_text(dc,410,16,0xd3cff6,s->optional ? L"Drop a file here  /  Esc to continue" :
                   L"Drop a file here  /  Enter to browse");
    }
}

static int SDLCALL setup_worker(void *arg) {
    SetupWindow *s = arg;
    int result = build_pack(s->base, s->rom, s->pack, s->redux, s->redux_only);
    SDL_AtomicSet(&s->done, 1);
    return result;
}

/* A ROM's size, with or without a copier header, or a .zip small enough to hold just that */
static bool rom_size_ok(const char *path, Sint64 size) {
    size_t len = strlen(path);
    if (len > 4 && !SDL_strcasecmp(path + len - 4, ".zip"))
        return size > 0 && size <= 0x310000;
    return size == 0x300000 || size == 0x300200;
}

static void setup_start(SetupWindow *s) {
    SDL_RWops *file = SDL_RWFromFile(s->rom, "rb");
    Sint64 size = file ? SDL_RWsize(file) : -1;
    if (file) SDL_RWclose(file);
    if (!rom_size_ok(s->rom, size)) {
        s->error = L"Choose a US EarthBound .sfc, .smc or .zip file.";
        return;
    }
    SDL_AtomicSet(&s->done, 0);
    s->worker = SDL_CreateThread(setup_worker, "Setup", s);
    s->busy = s->worker != NULL;
    s->error = s->busy ? NULL : L"Could not start setup. Please try again.";
}

static LRESULT CALLBACK setup_proc(HWND win, UINT msg, WPARAM wp, LPARAM lp) {
    SetupWindow *s = (SetupWindow *)GetWindowLongPtrW(win, GWLP_USERDATA);
    if (msg == WM_CREATE) {
        s = ((CREATESTRUCTW *)lp)->lpCreateParams;
        SetWindowLongPtrW(win, GWLP_USERDATA, (LONG_PTR)s);
        DragAcceptFiles(win, TRUE);
        SetTimer(win, 1, 50, NULL);
        return 0;
    }
    if (!s) return DefWindowProcW(win,msg,wp,lp);
    switch (msg) {
    case WM_TIMER:
        if (s->busy && SDL_AtomicGet(&s->done)) {
            int result;
            SDL_WaitThread(s->worker, &result);
            s->busy = false;
            if (result) {
                s->success = true;
                DestroyWindow(win);
                return 0;
            }
            s->error = L"Setup failed. Check the original US ROM and setup tool.";
        }
        InvalidateRect(win,NULL,FALSE);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc=BeginPaint(win,&ps), buf=CreateCompatibleDC(dc);
        HBITMAP bmp=CreateCompatibleBitmap(dc,800,500);
        HGDIOBJ old=SelectObject(buf,bmp);
        setup_paint(buf,s);
        RECT r;
        GetClientRect(win,&r);
        StretchBlt(dc,0,0,r.right,r.bottom,buf,0,0,800,500,SRCCOPY);
        SelectObject(buf,old);
        DeleteObject(bmp);
        DeleteDC(buf);
        EndPaint(win,&ps);
        return 0;
    }
    case WM_DROPFILES: {
        HDROP drop=(HDROP)wp;
        WCHAR file[1024];
        if (!s->busy) {
            if (DragQueryFileW(drop,0,NULL,0)<SDL_arraysize(file) &&
                DragQueryFileW(drop,0,file,SDL_arraysize(file)) &&
                WideCharToMultiByte(CP_UTF8,0,file,-1,s->rom,sizeof(s->rom),NULL,NULL))
                setup_start(s);
            else s->error = L"Please choose a shorter file path.";
        }
        DragFinish(drop);
        return 0;
    }
    case WM_LBUTTONUP:
    case WM_MOUSEMOVE: {
        RECT r;
        GetClientRect(win,&r);
        if (!r.right || !r.bottom) return 0;
        int x=GET_X_LPARAM(lp)*800/r.right, y=GET_Y_LPARAM(lp)*500/r.bottom;
        s->hover = x>=222 && x<578 && y>=349 && y<401;
        if (msg==WM_MOUSEMOVE || !s->hover) return 0;
        break;
    }
    case WM_KEYDOWN:
        if (wp==VK_ESCAPE) SendMessageW(win, WM_CLOSE, 0, 0);
        if (wp!=VK_RETURN && wp!=VK_SPACE) return 0;
        break;
    case WM_CLOSE:
        if (!s->busy) DestroyWindow(win);
        return 0;
    default:
        return DefWindowProcW(win,msg,wp,lp);
    }
    if (!s->busy && choose_rom(win,s->rom,sizeof(s->rom))) setup_start(s);
    return 0;
}

static bool setup_window(SetupWindow *s) {
    WNDCLASSW wc = {0};
    wc.hInstance = GetModuleHandleW(NULL);
    wc.lpfnWndProc = setup_proc;
    wc.lpszClassName = L"SaturnValleySetup";
    wc.hCursor = LoadCursorW(NULL, MAKEINTRESOURCEW(32512));
    if (!RegisterClassW(&wc)) return false;
    DWORD style = WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT r = {0,0,800,500};
    AdjustWindowRect(&r,style,FALSE);
    s->started=SDL_GetTicks();
    HWND win=CreateWindowW(wc.lpszClassName,L"SaturnValley Setup",style,
        CW_USEDEFAULT,CW_USEDEFAULT,r.right-r.left,r.bottom-r.top,NULL,NULL,wc.hInstance,s);
    if (win) {
        ShowWindow(win,SW_SHOW);
        MSG msg;
        while (IsWindow(win) && GetMessageW(&msg,NULL,0,0)>0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (s->busy) SDL_WaitThread(s->worker,NULL);
    } else report(true,"SaturnValley","Could not open setup. Try --rom FILE.");
    UnregisterClassW(wc.lpszClassName,wc.hInstance);
    return s->success;
}
