    {
        using fw031::menu::use_relative;
        CHECK(use_relative(true, false, false, 640, 480));
        CHECK(!use_relative(false, false, false, 640, 480));
        CHECK(!use_relative(true, true, false, 640, 480));
        CHECK(!use_relative(true, false, true, 640, 480));
        CHECK(!use_relative(true, false, false, 2560, 1440));
        CHECK(!use_relative(true, false, false, 640, 512));
        fw031::menu::Pointer pointer;
        re::mouse::Scaler sx, sy;
        auto p = pointer.sample(0, 0, true, false);
        // Keep the OS cursor pinned. Each motion sample gets integrated just
        // once by read_mouse, with the original 25% sensitivity and carry.
        for (int i = 0; i < 160; ++i)
            p = pointer.sample(p.x + sx.apply(16), p.y + sy.apply(12), true, false);
        CHECK(p.x == 639 && p.y == 479 && !p.discard_buttons);
        p = pointer.sample(p.x - 1, p.y - 1, true, true);
        CHECK(p.x == 638 && p.y == 478 && !p.discard_buttons);
        for (int i = 0; i < 2560; ++i)
            p = pointer.sample(p.x + sx.apply(-1), p.y + sy.apply(-1), true, false);
        CHECK(p.x == 0 && p.y == 0);
        pointer.sample(300, 180, true, false);
        pointer.blur();
        p = pointer.sample(639, 479, true, true);
        CHECK(p.x == 300 && p.y == 180 && p.discard_motion && p.discard_buttons);
        CHECK(pointer.sample(301, 181, true, true).discard_buttons);
        CHECK(pointer.sample(301, 181, true, false).discard_buttons);
        CHECK(!pointer.sample(301, 181, true, true).discard_buttons);
        p = pointer.sample(460, 300, false, true);
        CHECK(p.x == 301 && p.y == 181 && p.discard_motion && p.discard_buttons);
        CHECK(pointer.sample(639, 0, true, false).discard_motion);
        CHECK(!pointer.sample(302, 182, true, false).discard_motion);
        std::printf("FW relative menu pointer tests passed: motion, corners, focus, releases and mission exclusion\n");
    }
