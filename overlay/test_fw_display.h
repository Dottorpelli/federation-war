    {
        using fw031::display::choose;
        using fw031::display::U32;
        const auto listed = [](U32 w, U32 h) {
            return (w == 640 && h == 480) || (w == 1280 && h == 720) ||
                   (w == 1920 && h == 1080) || (w == 2560 && h == 1440) ||
                   (w == 3840 && h == 2160) || (w == 3440 && h == 1440);
        };
        CHECK(!choose(0, 0, 2, 0, listed).valid());
        CHECK(!choose(3840, 2160, 3, 0, listed).valid());
        CHECK(!choose(3840, 2161, 2, 0, listed).valid());
        CHECK(choose(1920, 1080, 1, 0, listed).scale == 1);
        CHECK(choose(3840, 2160, 1, 2, listed).scale == 2);
        CHECK(choose(3840, 2160, 1, 0, listed).scale == 3);
        CHECK(choose(2560, 1440, 1, 0, listed).scale == 2);
        CHECK(choose(3440, 1440, 1, 0, listed).scale == 1);
        const auto manual = choose(0, 0, 3, 0, listed);
        U32 old_w = 800, old_h = 600, old_full = 1;
        manual.select(true, old_w, old_h, old_full);
        CHECK(old_w == 800 && old_h == 600 && old_full == 1 && !manual.protects(0x1a0));
        CHECK(!choose(1920, 1080, 0, 0, listed).desktop());
        for (const U32 mode : {1u, 2u}) {
            for (const int width : {1920, 2560, 3840}) {
                const int height = width * 9 / 16;
                const auto p = choose(static_cast<U32>(width), static_cast<U32>(height), mode, 0, listed);
                CHECK(p.desktop() && (mode == 1 || p.scale == 1));
                CHECK(p.protects(0x1c4) && p.protects(0x1c8) && p.protects(0x1a0));
                CHECK(!p.protects(0x1cc) && !p.protects(0x1d0));
                for (const bool menu : {false, true, false, true, false}) {
                    U32 w = 1024, h = 768, exclusive = 1; // conflicting in-game values
                    p.select(menu, w, h, exclusive);
                    CHECK(exclusive == 0);
                    CHECK(menu ? (w == 640 && h == 480) : (w * p.scale == p.width && h * p.scale == p.height));
                    const int lw = static_cast<int>(w), lh = static_cast<int>(h);
                    const auto box = p.view(width, height, lw, lh);
                    const int expected = menu ? height * 4 / 3 : width;
                    CHECK(box.x == (width - expected) / 2 && box.y == 0 && box.w == expected && box.h == height);
                    const auto raster = fw031::ui_density::target_extent(box.w, box.h, {lw, lh});
                    CHECK(raster.width == expected && raster.height == height);
                    const auto end = re::cursor_to_game(box.w - 1, box.h - 1, box.w, box.h, 0, 0, lw, lh);
                    CHECK(end.x == lw - 1 && end.y == lh - 1);
                }
            }
        }
        std::printf("FW stable display tests passed: menu, mission, 1080p, 1440p, UHD, pointer and legacy fallback\n");
    }
