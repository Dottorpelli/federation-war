    // These run in the native re_tests display suite with no game data.
    {
        struct FitCase { int w, h, x, y, width, height; };
        constexpr FitCase cases[] = {
            {640,480,0,0,640,480}, {1280,720,160,0,960,720}, {1920,1080,240,0,1440,1080},
            {2560,1440,320,0,1920,1440}, {3440,1440,760,0,1920,1440},
            {3840,2160,480,0,2880,2160}, {5120,1440,1600,0,1920,1440}, {1080,1920,0,555,1080,810}
        };
        for (const auto& c : cases) {
            for (const int left : {0, -3440, 2560}) {
                const auto b = re::fullscreen_view(left, -200, c.w, c.h, 640, 480);
                CHECK(b.x == left + c.x && b.y == -200 + c.y && b.w == c.width && b.h == c.height);
                const auto map = [b](int x, int y) {
                    return re::cursor_to_game(x - b.x, y - b.y, b.w, b.h, 0, 0, 640, 480);
                };
                const auto mid = map(left + c.w / 2, -200 + c.h / 2);
                CHECK(mid.x == 320 && mid.y == 240);
                CHECK(map(b.x, b.y).x == 0 && map(b.x, b.y).y == 0);
                CHECK(map(b.x+b.w-1, b.y+b.h-1).x == 639 && map(b.x+b.w-1, b.y+b.h-1).y == 479);
                CHECK(map(b.x-40, b.y+b.h+40).x == 0 && map(b.x-40, b.y+b.h+40).y == 479);
                CHECK(map(b.x+b.w+40, b.y-40).x == 639 && map(b.x+b.w+40, b.y-40).y == 0);
            }
        }
        const auto native = re::aspect_fit(2560, 1440, 2560, 1440);
        CHECK(native.x == 0 && native.y == 0 && native.w == 2560 && native.h == 1440);
        const auto pos = re::cursor_to_game(2600-760, 1400, 1920, 1440, 0, 0, 640, 480);
        CHECK(pos.x == 613 && pos.y == 466);
        const auto row = fw031::menu::place(320.f, 466.f, 14, 53, 170);
        CHECK(row.visible && row.right == 255.f && row.top == 466.f);
        const auto above = fw031::menu::place(320.f, 466.f, 14, 66, 252);
        CHECK(above.visible && above.right == 320.f && above.top == 451.f);
        CHECK(!fw031::menu::place(320.f, 466.f, 14, 60, 321).visible);
        CHECK(!fw031::menu::place(320.f, 466.f, 0, 60, 140).visible);
        std::printf("FW menu and fullscreen pointer tests: %s\n", fw031::menu::label);
    }
