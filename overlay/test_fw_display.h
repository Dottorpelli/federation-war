    {
        using fw031::display::choose;
        using fw031::display::U32;
        fw031::display::Modes listed;
        listed.add(3440, 1440);
        listed.add(640, 480);
        listed.add(1280, 720);
        listed.add(1920, 1080);
        listed.add(2560, 1440);
        listed.add(3840, 2160);
        listed.add(3440, 1440);
        CHECK(listed.count == 6);
        CHECK(!choose(0, 0, 2, 0, listed).valid());
        CHECK(!choose(3840, 2160, 3, 0, listed).valid());
        CHECK(!choose(3840, 2161, 2, 0, listed).valid());
        CHECK(choose(1920, 1080, 1, 0, listed).scale == 1);
        CHECK(choose(3840, 2160, 1, 2, listed).scale == 2);
        CHECK(choose(3840, 2160, 1, 0, listed).scale == 3);
        CHECK(choose(2560, 1440, 1, 0, listed).scale == 2);
        // #3787: 1720x720 is absent. Use the best listed game mode,
        // keeping a 3440x1440 output, centred image and aligned cursor.
        for (const U32 mode : {0u, 1u}) {
            const auto wide = choose(3440, 1440, mode, 0, listed);
            CHECK(wide.scale == 2 && wide.width == 3440 && wide.height == 1440);
            for (const bool menu : {false, true, false}) {
                U32 w = 0, h = 0, exclusive = 1;
                wide.select(menu, w, h, exclusive);
                CHECK(exclusive == 0);
                CHECK(menu ? (w == 640 && h == 480) : (w == 1280 && h == 720));
                const int lw = static_cast<int>(w), lh = static_cast<int>(h);
                const auto box = wide.view(3440, 1440, lw, lh);
                CHECK(box.x == (menu ? 760 : 440) && box.y == 0);
                CHECK(box.w == (menu ? 1920 : 2560) && box.h == 1440);
                const auto raster = fw031::ui_density::target_extent(box.w, box.h, {lw, lh});
                CHECK(raster.width == box.w && raster.height == box.h);
                const auto center = re::cursor_to_game(1720 - box.x, 720 - box.y, box.w, box.h, 0, 0, lw, lh);
                CHECK(center.x == lw / 2 && center.y == lh / 2);
            }
        }
        CHECK(choose(3440, 1440, 2, 2, listed).game_width == 3440);
        CHECK(choose(3440, 1440, 1, 1, listed).game_width == 3440);
        auto exact = listed;
        exact.add(1720, 720);
        CHECK(choose(3440, 1440, 1, 2, exact).game_width == 1720);
        fw031::display::Modes threshold;
        threshold.add(3440, 1440);
        threshold.add(1696, 647);
        CHECK(choose(3440, 1440, 1, 2, threshold).game_width == 3440);
        threshold.add(1696, 648);
        CHECK(choose(3440, 1440, 1, 2, threshold).game_width == 1696);
        fw031::display::Modes reduced;
        reduced.add(3440, 1440);
        reduced.add(1280, 720);
        CHECK(choose(3440, 1440, 1, 3, reduced).game_width == 1280);
        CHECK(choose(3440, 1440, 1, 99, reduced).game_width == 1280);
        for (U32 i = 0; i < 80; ++i) reduced.add(2400 - i, 1080);
        CHECK(reduced.count == 64 && reduced.contains(reduced.pack(2339, 1080)));
        CHECK(!reduced.contains(reduced.pack(2338, 1080)));
        for (int i = 1; i < reduced.count; ++i) CHECK(reduced.values[i - 1] < reduced.values[i]);
        const auto manual = choose(0, 0, 3, 0, listed);
        // A 1600x900 client rounds 640x480 to 1280x960 in legacy fit.
        // The managed profile must expose both the top and bottom menu rows.
        const auto window = choose(1920, 1080, 0, 0, listed);
        const auto fit = window.view(1600, 900, 640, 480);
        CHECK(fit.x == 200 && fit.y == 0 && fit.w == 1200 && fit.h == 900);
        CHECK(re::cursor_to_game(1199, 899, fit.w, fit.h, 0, 0, 640, 480).y == 479);
        CHECK(manual.view(1600, 900, 640, 480).h == d3d::fit(1600, 900, 640, 480).h);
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
        std::printf("FW stable display tests passed: menu, mission, 1080p, 1440p, ultrawide, UHD, pointer and legacy fallback\n");
    }
